#include "LocalSensors.h"
#include "RateUnits.h"
#include "GpuNaming.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QNetworkInterface>
#include <QCoreApplication>
#include <QVariantMap>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {
QByteArray readOnly(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

bool readNumber(const QString &path, double &number)
{
    bool ok = false;
    const double parsed = QString::fromLatin1(readOnly(path)).trimmed().toDouble(&ok);
    if (!ok || !std::isfinite(parsed)) return false;
    number = parsed;
    return true;
}

QString fmt(double number, const QString &suffix, int digits = 1)
{
    return QString::number(number, 'f', digits) + suffix;
}

QString gpuHardwareIdFromSystem(const QString &devicePath)
{
    // All values come from Linux sysfs, not an application-maintained GPU list.
    // Include the PCI location so identical board models in different slots
    // can have different display labels.
    const QString vendor = QString::fromLatin1(readOnly(devicePath + "vendor")).trimmed();
    const QString device = QString::fromLatin1(readOnly(devicePath + "device")).trimmed();
    if (vendor.isEmpty() || device.isEmpty()) return {};
    const QString subVendor = QString::fromLatin1(readOnly(devicePath + "subsystem_vendor")).trimmed();
    const QString subDevice = QString::fromLatin1(readOnly(devicePath + "subsystem_device")).trimmed();
    const QString revision = QString::fromLatin1(readOnly(devicePath + "revision")).trimmed();
    const QString pciAddress = QFileInfo(QDir(devicePath).canonicalPath()).fileName();
    if (pciAddress.isEmpty()) return {};
    return QStringLiteral("pci|") + pciAddress + QLatin1Char('|') + vendor
           + QLatin1Char('|') + device + QLatin1Char('|') + subVendor
           + QLatin1Char('|') + subDevice + QLatin1Char('|') + revision;
}

QString gpuNameFromSystem(const QString &devicePath)
{
    const QString product = QString::fromLatin1(readOnly(devicePath + "product_name")).trimmed();
    const QString vendor = QString::fromLatin1(readOnly(devicePath + "vendor")).trimmed();
    const QString device = QString::fromLatin1(readOnly(devicePath + "device")).trimmed();
    const QString subVendor = QString::fromLatin1(readOnly(devicePath + "subsystem_vendor")).trimmed();
    const QString subDevice = QString::fromLatin1(readOnly(devicePath + "subsystem_device")).trimmed();
    GpuNaming::PciNames names;
    // Optional local distribution database. Avoid lspci and its synchronous
    // child termination path altogether. Keep the existing naming precedence
    // and persisted hardware-ID overrides. No bundled PCI database or network.
    constexpr qint64 maxDatabaseBytes = qint64{8} * 1024 * 1024;
    for (const QString &path : {QStringLiteral("/usr/share/misc/pci.ids"),
                                QStringLiteral("/usr/share/hwdata/pci.ids"),
                                QStringLiteral("/usr/share/pci.ids")}) {
        QFile database(path);
        if (!database.open(QIODevice::ReadOnly)) continue;
        const QByteArray bytes = database.read(maxDatabaseBytes + 1);
        if (bytes.size() > maxDatabaseBytes || database.error() != QFileDevice::NoError) continue;
        names = GpuNaming::pciNames(bytes, vendor, device, subVendor, subDevice);
        if (!names.device.isEmpty() || !names.subsystem.isEmpty()) break;
    }
    return GpuNaming::friendlyName(product, names);
}

// Current active amdgpu DPM level is marked by '*'. Do not take the maximum
// possible clock as the actual clock if there is no active level.
bool activeDpmClock(const QString &path, double &mhz)
{
    static const QRegularExpression active(
        QStringLiteral(R"(^\s*\d+:\s*([0-9.]+)\s*MHz\s*\*)"),
        QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    const auto match = active.match(QString::fromLatin1(readOnly(path)));
    if (!match.hasMatch()) return false;
    bool ok = false;
    const double clock = match.captured(1).toDouble(&ok);
    if (!ok || clock < 1 || clock > 10000) return false;
    mhz = clock;
    return true;
}

} // namespace

LocalSensors::LocalSensors(QObject *parent) : QAbstractListModel(parent)
{
    m_cpuTopology = CpuTopology::detect();
    m_cpuModelName = m_cpuTopology.model;
    put("cpu.load", "CPU", "Total utilization", "Sampling…", false);
    put("cpu.clock", "CPU", "Clock speed", "Unavailable", false);
    put("cpu.temperature", "CPU", "CPU temperature", "Unavailable", false);
    put("memory.load", "RAM", "Memory used", "Unavailable", false);
    put("memory.available", "RAM", "Available memory", "Unavailable", false);
    put("gpu.load", "GPU", "GPU utilization", "Unavailable", false);
    put("gpu.vram", "GPU", "VRAM used", "Unavailable", false);
    put("gpu.temperature", "GPU", "GPU temperature", "Unavailable", false);
    put("disk.root", "Disk", "Root filesystem used", "Unavailable", false);
    put("disk.used", "Disk", "Used space", "Unavailable", false);
    put("disk.available", "Disk", "Available space", "Unavailable", false);

    m_clock.start();
    m_timer.setInterval(1000);
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &LocalSensors::sample);
    m_timer.start();
    QTimer::singleShot(0, this, &LocalSensors::sample);
}

int LocalSensors::rowCount(const QModelIndex &parent) const
{
    // put() caps the number of rows at the int model API's limit.
    return parent.isValid() ? 0 : static_cast<int>(m_items.size());
}

QVariant LocalSensors::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size()) {
        return {};
    }
    const Item &item = m_items.at(index.row());
    switch (role) {
    case CategoryRole: return item.category;
    case LabelRole: return item.label;
    case DisplayRole: return item.display;
    case AvailableRole: return item.available;
    case HistoryRole: return item.history;
    case HistoryTimeRole: return item.historyTimes;
    case SensorIdRole: return item.id;
    case DriveMountRole: return item.driveMount;
    case DriveLabelRole: return item.driveLabel;
    case CurrentValueRole: return item.currentValue;
    default: return {};
    }
}

QHash<int, QByteArray> LocalSensors::roleNames() const
{
    return {{CategoryRole, "category"}, {LabelRole, "label"},
            {DisplayRole, "display"}, {AvailableRole, "available"},
            {HistoryRole, "history"}, {HistoryTimeRole, "historyTimes"},
            {SensorIdRole, "sensorId"},
            {DriveMountRole, "driveMount"}, {DriveLabelRole, "driveLabel"},
            {CurrentValueRole, "currentValue"}};
}

void LocalSensors::put(const QString &id, const QString &category, const QString &label,
                       const QString &display, bool available, std::optional<double> raw,
                       const QString &driveMount, const QString &driveLabel)
{
    if (!m_ids.contains(id)) {
        const int row = rowCount();
        if (row == std::numeric_limits<int>::max()) {
            qWarning("Local sensor model reached its row limit");
            return;
        }
        beginInsertRows({}, row, row);
        Item item;
        item.id = id;
        item.category = category;
        item.label = label;
        m_items.append(item);
        m_ids.insert(id, row);
        endInsertRows();
    }
    const int row = m_ids.value(id);
    m_sampledIds.insert(id);
    Item &item = m_items[row];
    item.display = display;
    item.available = available;
    item.currentValue = available && raw.has_value() ? QVariant(*raw) : QVariant{};
    if (!driveMount.isEmpty()) item.driveMount = driveMount;
    if (!driveLabel.isEmpty()) item.driveLabel = driveLabel;
    if (available && raw.has_value()) {
        item.history.append(*raw);
        item.historyTimes.append(m_clock.elapsed());
        // At most 15 minutes of 1 Hz history (plus one endpoint) per metric.
        // Cap by count as well so a misbehaving sensor cannot grow memory.
        if (item.history.size() > 901) {
            item.history.removeFirst();
            item.historyTimes.removeFirst();
        }
    } else {
        // Text readings have no numeric graph data. Failure must not leave a
        // chart apparently current when the underlying sensor has disappeared.
        item.history.clear();
        item.historyTimes.clear();
    }
    Q_EMIT dataChanged(index(row), index(row),
                       {DisplayRole, AvailableRole, CurrentValueRole, HistoryRole, HistoryTimeRole,
                        DriveMountRole, DriveLabelRole});
}

void LocalSensors::invalidateMissingReadings()
{
    // Every row must be renewed by the current poll. Otherwise a transient
    // parse/sysfs failure could leave yesterday's value labelled "available".
    for (int row = 0; row < m_items.size(); ++row) {
        Item &item = m_items[row];
        if (m_sampledIds.contains(item.id)) continue;
        if (!item.available && item.display == QLatin1String("Unavailable")
            && item.history.isEmpty()) continue;
        item.available = false;
        item.display = QStringLiteral("Unavailable");
        item.currentValue = {};
        item.history.clear();
        item.historyTimes.clear();
        Q_EMIT dataChanged(index(row), index(row),
                           {DisplayRole, AvailableRole, CurrentValueRole, HistoryRole, HistoryTimeRole});
    }
}

void LocalSensors::resetGpuHistory()
{
    // A new selected GPU must not inherit another board's sparkline history.
    for (int row = 0; row < m_items.size(); ++row) {
        Item &item = m_items[row];
        if (item.category != QLatin1String("GPU")) continue;
        if (item.history.isEmpty() && item.historyTimes.isEmpty()) continue;
        item.currentValue = {};
        item.history.clear();
        item.historyTimes.clear();
        Q_EMIT dataChanged(index(row), index(row),
                           {CurrentValueRole, HistoryRole, HistoryTimeRole});
    }
}

void LocalSensors::removeSensorRow(int row)
{
    // Keep QAbstractItemModel and the ID-to-row index consistent. Only called
    // for transient sensors after their device has disappeared.
    const QString id = m_items.at(row).id;
    beginRemoveRows({}, row, row);
    m_items.removeAt(row);
    m_ids.remove(id);
    for (int i = row; i < m_items.size(); ++i)
        m_ids[m_items.at(i).id] = i;
    endRemoveRows();
}

void LocalSensors::pruneMissingNetworkSensors(const QStringList &activeAdapters)
{
    for (int row = rowCount() - 1; row >= 0; --row) {
        const QString id = m_items.at(row).id;
        if (!id.startsWith(QLatin1String("network."))) continue;
        // Interface names can themselves contain dots (e.g. VLAN links), so
        // strip only the final metric suffix (.rx, .tx, .ipv4).
        const qsizetype lastDot = id.lastIndexOf(QLatin1Char('.'));
        if (lastDot <= 8) continue;
        const QString adapter = id.mid(8, lastDot - 8);
        if (!activeAdapters.contains(adapter)) removeSensorRow(row);
    }
    for (auto it = m_previousNetwork.begin(); it != m_previousNetwork.end(); ) {
        if (!activeAdapters.contains(it.key())) it = m_previousNetwork.erase(it);
        else ++it;
    }
}

void LocalSensors::pruneMissingVolumeSensors(const QStringList &activeMounts)
{
    for (int row = rowCount() - 1; row >= 0; --row) {
        const auto &item = m_items.at(row);
        if (item.id.startsWith(QLatin1String("disk.volume."))
            && !activeMounts.contains(item.driveMount))
            removeSensorRow(row);
    }
    for (auto it = m_previousVolumeIo.begin(); it != m_previousVolumeIo.end(); ) {
        if (!activeMounts.contains(it.key())) {
            m_previousVolumeIoTime.remove(it.key());
            m_previousVolumeDevice.remove(it.key());
            it = m_previousVolumeIo.erase(it);
        } else {
            ++it;
        }
    }
}

void LocalSensors::sampleCpuCounters(const QByteArray &procStat)
{
    const auto snapshot = ProcParsing::cpuSnapshot(procStat);
    const auto &cpu = snapshot.aggregate;
    if (cpu.valid && m_previousCpu.valid && cpu.total > m_previousCpu.total
        && cpu.idle >= m_previousCpu.idle
        && cpu.idle - m_previousCpu.idle <= cpu.total - m_previousCpu.total) {
        const double all = static_cast<double>(cpu.total - m_previousCpu.total);
        const double idle = static_cast<double>(cpu.idle - m_previousCpu.idle);
        const double busy = qBound(0.0, 100.0 * (1.0 - idle / all), 100.0);
        put("cpu.load", "CPU", "Total utilization", fmt(busy, "%"), true, busy);
    }
    m_previousCpu = cpu;

    // Per-logical-CPU utilization, opt-in in Monitoring to avoid 32 default rows.
    const auto &cores = snapshot.cores;
    QList<int> coreNumbers = cores.keys();
    std::sort(coreNumbers.begin(), coreNumbers.end());
    for (const int coreIndex : coreNumbers) {
        const auto current = cores.value(coreIndex);
        const auto previous = m_previousCores.value(coreIndex);
        if (!previous.valid || current.total <= previous.total || current.idle < previous.idle
            || current.idle - previous.idle > current.total - previous.total)
            continue;
        const double elapsed = static_cast<double>(current.total - previous.total);
        const double idle = static_cast<double>(current.idle - previous.idle);
        const double busy = qBound(0.0, 100.0 * (1.0 - idle / elapsed), 100.0);
        put(QStringLiteral("cpu.core.%1").arg(coreIndex), "CPU",
            QStringLiteral("Logical CPU %1").arg(coreIndex), fmt(busy, "%"), true, busy);
    }
    m_previousCores = cores;
}

void LocalSensors::sampleMemory(const QByteArray &meminfo)
{
    const auto mem = ProcParsing::memory(meminfo);
    if (mem.valid) {
        constexpr double KiBPerGiB = 1024.0 * 1024.0;
        const double used = static_cast<double>(mem.totalKiB - mem.availableKiB);
        const double total = static_cast<double>(mem.totalKiB);
        const double percent = 100.0 * used / total;
        put("memory.load", "RAM", "Memory used",
            QStringLiteral("%1 GiB / %2 GiB (%3%)")
                .arg(used / KiBPerGiB, 0, 'f', 1)
                .arg(total / KiBPerGiB, 0, 'f', 1)
                .arg(percent, 0, 'f', 1), true, percent);
        const double availableGiB = static_cast<double>(mem.availableKiB) / KiBPerGiB;
        put("memory.available", "RAM", "Available memory",
            fmt(availableGiB, " GiB"), true, availableGiB);
        if (mem.hasCache) {
            const double cacheGiB = static_cast<double>(mem.cachedKiB) / KiBPerGiB;
            put("memory.cached", "RAM", "Page cache", fmt(cacheGiB, " GiB"), true, cacheGiB);
        }
        if (mem.hasSwap && mem.swapTotalKiB > 0) {
            const double swapTotalGiB = static_cast<double>(mem.swapTotalKiB) / KiBPerGiB;
            const double swapUsedGiB = static_cast<double>(mem.swapTotalKiB - mem.swapFreeKiB) / KiBPerGiB;
            put("memory.swap", "RAM", "Swap used",
                QStringLiteral("%1 / %2 GiB")
                    .arg(swapUsedGiB, 0, 'f', 1).arg(swapTotalGiB, 0, 'f', 1),
                true, swapUsedGiB);
        }
    }
}

void LocalSensors::sample()
{
    m_sampledIds.clear();
    sampleCpuCounters(readOnly("/proc/stat"));
    double kilohertz = 0.0;
    if (readNumber(QStringLiteral("/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq"), kilohertz)) {
        put("cpu.clock", "CPU", "Clock speed", fmt(kilohertz / 1000.0, " MHz", 0), true,
            kilohertz / 1000.0);
    } else {
        static const QRegularExpression mhz(R"((?:^|\n)cpu MHz\s*:\s*([0-9.]+))");
        const auto match = mhz.match(QString::fromLatin1(readOnly(QStringLiteral("/proc/cpuinfo"))));
        if (match.hasMatch()) {
            const double value = match.captured(1).toDouble();
            put("cpu.clock", "CPU", "Clock speed", fmt(value, " MHz", 0), true, value);
        }
    }

    sampleMemory(readOnly("/proc/meminfo"));

    sampleGpu();
    sampleCpuTemperature();

    const qint64 now = m_clock.elapsed();
    sampleDrives(now);
    const auto adapters = ProcParsing::network(readOnly("/proc/net/dev"));
    QStringList names;
    QSet<QString> physical;
    for (const auto &adapter : adapters) {
        names.append(adapter.interfaceName);
        if (QFileInfo::exists(QStringLiteral("/sys/class/net/")
                              + adapter.interfaceName + QStringLiteral("/device"))) {
            physical.insert(adapter.interfaceName);
        }
    }
    if (names != m_networkAdapters || physical != m_physicalNetworkAdapters) {
        m_networkAdapters = names;
        m_physicalNetworkAdapters = physical;
        Q_EMIT networkAdaptersChanged();
    }
    QHash<QString, QString> ipv4;
    QHash<QString, int> interfaceIds;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        if (!names.contains(iface.name())) continue;
        interfaceIds.insert(iface.name(), iface.index());
        for (const auto &entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.ip().isNull()) {
                ipv4.insert(iface.name(), entry.ip().toString());
                break;
            }
        }
    }
    sampleNetwork(adapters, ipv4, interfaceIds, now);
    invalidateMissingReadings();
}

void LocalSensors::sampleNetwork(const QList<ProcParsing::NetworkCounters> &adapters,
                                 const QHash<QString, QString> &ipv4,
                                 const QHash<QString, int> &interfaceIds, qint64 now)
{
    QStringList names;
    for (const auto &adapter : adapters) {
        names.append(adapter.interfaceName);
        const QString &name = adapter.interfaceName;
        const QString category = QStringLiteral("Network · ") + name;
        // Reused names with a different kernel interface index warm up again.
        // The unavailable rate writes below clear their previous history.
        if (m_previousNetwork.contains(name) && m_previousNetTime >= 0
            && now > m_previousNetTime && interfaceIds.value(name) > 0
            && m_previousInterfaceIds.value(name) == interfaceIds.value(name)) {
            const auto prior = m_previousNetwork.value(name);
            if (adapter.rxBytes >= prior.rxBytes && adapter.txBytes >= prior.txBytes) {
                const double elapsedSeconds = static_cast<double>(now - m_previousNetTime) / 1000.0;
                const double rx = static_cast<double>(adapter.rxBytes - prior.rxBytes) / 1024.0 / elapsedSeconds;
                const double tx = static_cast<double>(adapter.txBytes - prior.txBytes) / 1024.0 / elapsedSeconds;
                put("network." + name + ".rx", category, "Download", RateUnits::formatKiBPerSecond(rx), true, rx);
                put("network." + name + ".tx", category, "Upload", RateUnits::formatKiBPerSecond(tx), true, tx);
            } else {
                // Interface counters reset, or a transient parse error left an
                // invalid baseline. Never display the old measured rate.
                put("network." + name + ".rx", category, "Download", "Sampling…", false);
                put("network." + name + ".tx", category, "Upload", "Sampling…", false);
            }
        } else {
            put("network." + name + ".rx", category, "Download", "Sampling…", false);
            put("network." + name + ".tx", category, "Upload", "Sampling…", false);
        }
        const QString address = ipv4.value(name);
        if (!address.isEmpty())
            put("network." + name + ".ipv4", category, "Local IPv4", address, true);
        m_previousNetwork.insert(name, adapter);
    }
    m_previousNetTime = now;
    m_previousInterfaceIds = interfaceIds;
    // No stale histories/cache entries for unplugged or renamed interfaces.
    pruneMissingNetworkSensors(names);
}

void LocalSensors::sampleGpu(const QString &drmRoot)
{
    const QStringList entries = QDir(drmRoot).entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
    static const QRegularExpression cardName("^card[0-9]+$");
    // Preserve the current hardware identity through transient failures. A
    // live selected device is not replaced merely because another GPU has a
    // readable utilization counter this tick. Re-evaluate on removal or a
    // confirmed identity change, not on sensor availability alone.
    QString selected;
    double selectedBusy = 0.0;
    bool haveBusy = false;
    const QString previousPath = m_gpuIdentity.section(QLatin1Char('|'), 0, 0);
    QStringList candidates;
    for (const QString &card : entries) {
        if (cardName.match(card).hasMatch())
            candidates.append(QDir(drmRoot).filePath(card + "/device") + QLatin1Char('/'));
    }
    if (!previousPath.isEmpty() && candidates.contains(previousPath) && QDir(previousPath).exists()) {
        const QString observedId = gpuHardwareIdFromSystem(previousPath);
        // A temporary failed identity read is not evidence of replacement.
        if (observedId.isEmpty() || observedId == m_gpuHardwareId)
            selected = previousPath;
    }
    if (selected.isEmpty()) {
        for (const QString &path : candidates) {
            if (readNumber(path + "gpu_busy_percent", selectedBusy)) {
                selected = path;
                break;
            }
        }
    }
    if (selected.isEmpty()) {
        for (const QString &path : candidates) {
            double value = 0.0, total = 0.0;
            bool supported = readNumber(path + "mem_info_vram_used", value)
                && readNumber(path + "mem_info_vram_total", total) && total > 0;
            supported = supported || activeDpmClock(path + "pp_dpm_sclk", value)
                || activeDpmClock(path + "pp_dpm_mclk", value);
            const QString root = path + "hwmon/";
            for (const QString &h : QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                const QString base = root + h + "/";
                if (readNumber(base + "temp1_input", value)
                    || (readNumber(base + "freq1_input", value) && value >= 1e6 && value <= 1e10)
                    || (readNumber(base + "fan1_input", value) && value >= 0 && value < 50000)
                    || (readNumber(base + "in0_input", value) && value > 0 && value < 10000)
                    || (readNumber(base + "power1_average", value) && value >= 0 && value < 2000000000)) {
                    supported = true;
                    break;
                }
            }
            if (supported) { selected = path; break; }
        }
    }
    if (!selected.isEmpty())
        haveBusy = readNumber(selected + "gpu_busy_percent", selectedBusy);
    if (!selected.isEmpty()) {
        const QString &devicePath = selected;
        double busy = selectedBusy;
        QString hardwareId = gpuHardwareIdFromSystem(devicePath);
        if (devicePath == previousPath && hardwareId.isEmpty())
            hardwareId = m_gpuHardwareId;
        const QString identity = devicePath + QLatin1Char('|') + hardwareId;
        if (m_gpuIdentity != identity) {
            resetGpuHistory();
            m_gpuIdentity = identity;
            m_gpuModelName = gpuNameFromSystem(devicePath);
            m_gpuHardwareId = hardwareId;
            Q_EMIT hardwareNamesChanged();
        }
        if (haveBusy) {
            busy = qBound(0.0, busy, 100.0);
            put("gpu.load", "GPU", "GPU utilization", fmt(busy, "%"), true, busy);
        }

        double used = 0.0;
        double total = 0.0;
        if (readNumber(devicePath + "mem_info_vram_used", used)
            && readNumber(devicePath + "mem_info_vram_total", total) && total > 0) {
            const double percent = qBound(0.0, used * 100.0 / total, 100.0);
            put("gpu.vram", "GPU", "VRAM used",
                QStringLiteral("%1 GiB / %2 GiB (%3%)")
                    .arg(used / 1073741824.0, 0, 'f', 1)
                    .arg(total / 1073741824.0, 0, 'f', 1)
                    .arg(percent, 0, 'f', 1), true, percent);
        }

        double coreMHz = 0.0;
        // freq1_input is in Hz. Prefer it over the optional DPM state table.
        double freqHz = 0.0;
        const QString hwmonRoot = devicePath + "hwmon/";
        const QStringList hwmon = QDir(hwmonRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        bool haveCoreClock = false;
        for (const QString &h : hwmon) {
            if (readNumber(hwmonRoot + h + "/freq1_input", freqHz)
                && freqHz >= 1e6 && freqHz <= 1e10) {
                coreMHz = freqHz / 1e6;
                haveCoreClock = true;
                break;
            }
        }
        if (!haveCoreClock)
            haveCoreClock = activeDpmClock(devicePath + "pp_dpm_sclk", coreMHz);
        if (haveCoreClock)
            put("gpu.clock", "GPU", "Core clock", fmt(coreMHz, " MHz", 0), true, coreMHz);
        double vramMHz = 0.0;
        if (activeDpmClock(devicePath + "pp_dpm_mclk", vramMHz))
            put("gpu.vram_clock", "GPU", "VRAM clock", fmt(vramMHz, " MHz", 0), true, vramMHz);

        bool fanFound = false, voltageFound = false, powerFound = false;
        for (const QString &h : hwmon) {
            const QString base = hwmonRoot + h + "/";
            double val = 0.0;
            if (!fanFound && readNumber(base + "fan1_input", val) && val >= 0 && val < 50000) {
                put("gpu.fan", "GPU", "Fan speed", fmt(val, " RPM", 0), true, val);
                fanFound = true;
            }
            if (!voltageFound && readNumber(base + "in0_input", val) && val > 0 && val < 10000) {
                put("gpu.voltage", "GPU", "Core voltage", fmt(val / 1000.0, " V", 3), true, val / 1000.0);
                voltageFound = true;
            }
            if (!powerFound && readNumber(base + "power1_average", val) && val >= 0 && val < 2000000000) {
                put("gpu.power", "GPU", "Board power", fmt(val / 1000000.0, " W", 1), true, val / 1000000.0);
                powerFound = true;
            }
        }

        for (const QString &h : hwmon) {
            double milliCelsius = 0.0;
            if (readNumber(hwmonRoot + h + "/temp1_input", milliCelsius)) {
                const double c = milliCelsius / 1000.0;
                put("gpu.temperature", "GPU", "GPU temperature", fmt(c, " °C"), true, c);
                break;
            }
        }
        return; // One GPU at a time; never combine readings from different cards.
    }
    // A transient failed utilization read must not cause GPU identity churn.
    // Drop the hardware name if the previous card vanished or was replaced.
    const QString observedId = previousPath.isEmpty() ? QString{} : gpuHardwareIdFromSystem(previousPath);
    if (!m_gpuIdentity.isEmpty()
        && (!QDir(previousPath).exists()
            || (!observedId.isEmpty() && observedId != m_gpuHardwareId))) {
        m_gpuIdentity.clear();
        m_gpuModelName.clear();
        m_gpuHardwareId.clear();
        resetGpuHistory();
        Q_EMIT hardwareNamesChanged();
    }
}

void LocalSensors::sampleCpuTemperature()
{
    const QString root = "/sys/class/hwmon/";
    const QStringList dirs = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    bool foundTemperature = false, foundVoltage = false, foundFan = false;
    const qint64 now = m_clock.elapsed();
    if (now < m_nextCpuFanSearch && !m_cpuFanPath.isEmpty()) {
        double rpm = 0.0;
        const QString labelPath = m_cpuFanPath.chopped(5) + QStringLiteral("label");
        const QString label = QString::fromLatin1(readOnly(labelPath)).trimmed();
        const bool cpuLabel = label.contains(QLatin1String("CPU"), Qt::CaseInsensitive)
            || label.contains(QLatin1String("processor"), Qt::CaseInsensitive);
        if (cpuLabel && readNumber(m_cpuFanPath, rpm) && rpm >= 0 && rpm < 50000) {
            put("cpu.fan", "CPU", "CPU fan", fmt(rpm, " RPM", 0), true, rpm);
            foundFan = true;
        } else {
            m_cpuFanPath.clear();
            m_nextCpuFanSearch = now;
        }
    }
    const bool searchFan = !foundFan && now >= m_nextCpuFanSearch;
    if (searchFan) {
        m_cpuFanPath.clear();
        m_nextCpuFanSearch = now + 10000;
    }
    for (const QString &dir : dirs) {
        const QString base = root + dir + "/";
        const QString name = QString::fromLatin1(readOnly(base + "name")).trimmed();
        if ((name == QLatin1String("k10temp") || name == QLatin1String("coretemp"))
            && !foundTemperature) {
            double milliCelsius = 0.0;
            if (readNumber(base + "temp1_input", milliCelsius)) {
                const double c = milliCelsius / 1000.0;
                put("cpu.temperature", "CPU", "CPU temperature", fmt(c, " °C"), true, c);
                foundTemperature = true;
            }
        }
        // k10temp in0_input is Vcore in millivolts, when provided by the chip.
        if (name == QLatin1String("k10temp") && !foundVoltage) {
            double millivolts = 0.0;
            if (readNumber(base + "in0_input", millivolts) && millivolts > 0 && millivolts < 3000) {
                const double volts = millivolts / 1000.0;
                put("cpu.voltage", "CPU", "Core voltage", fmt(volts, " V", 3), true, volts);
                foundVoltage = true;
            }
        }
        // Only associate a motherboard fan with CPU when a label says so.
        if (searchFan && !foundFan) {
            for (int i = 1; i <= 16; ++i) {
                const QString prefix = QStringLiteral("fan%1_").arg(i);
                const QString label = QString::fromLatin1(readOnly(base + prefix + "label")).trimmed();
                if (!label.contains(QLatin1String("CPU"), Qt::CaseInsensitive)
                    && !label.contains(QLatin1String("processor"), Qt::CaseInsensitive))
                    continue;
                double rpm = 0.0;
                if (readNumber(base + prefix + "input", rpm) && rpm >= 0 && rpm < 50000) {
                    put("cpu.fan", "CPU", "CPU fan", fmt(rpm, " RPM", 0), true, rpm);
                    m_cpuFanPath = base + prefix + "input";
                    foundFan = true;
                    break;
                }
            }
        }
    }
}

void LocalSensors::resetDriveBaseline(const QString &mount)
{
    m_previousVolumeIo.remove(mount);
    m_previousVolumeIoTime.remove(mount);
    m_previousVolumeDevice.remove(mount);
    // Remounts at the same path must not inherit another filesystem's history.
    for (int row = 0; row < m_items.size(); ++row) {
        Item &item = m_items[row];
        if (item.driveMount != mount) continue;
        item.available = false;
        item.display = QStringLiteral("Unavailable");
        item.currentValue = {};
        item.history.clear();
        item.historyTimes.clear();
        Q_EMIT dataChanged(index(row), index(row),
                           {DisplayRole, AvailableRole, CurrentValueRole, HistoryRole, HistoryTimeRole});
    }
}

LocalSensors::DriveIdentity::DriveIdentity(const DriveStorage::Reading &reading)
    : mount(reading.mount), mountId(reading.mountId), block(reading.block), filesystem(reading.filesystem)
{
}

bool LocalSensors::DriveIdentity::matches(const DriveStorage::Reading &reading) const
{
    return mount == reading.mount && mountId == reading.mountId
        && block == reading.block && filesystem == reading.filesystem;
}

void LocalSensors::invalidateDriveCapacity(DriveStorage::Reading &reading)
{
    reading.capacityValid = false;
    m_driveCapacityDirty.remove(reading.mount);
    m_driveLastSuccess.remove(reading.mount);
}

void LocalSensors::applyDriveReply(const DriveIdentity &identity, const QByteArray &reply,
                                  const std::optional<DriveStorage::Snapshot> &live)
{
    // A callback can arrive before the next inventory refresh sees the remount.
    if (!live || std::none_of(live->cbegin(), live->cend(), [&](const auto &r) {
            return identity.matches(r);
        })) return;
    const auto current = std::find_if(m_driveReadings.begin(), m_driveReadings.end(),
                                      [&](const auto &r) { return identity.matches(r); });
    if (current == m_driveReadings.end()) return;

    const auto next = DriveStorage::decode(reply);
    if (!next || !identity.matches(next->first()) || !next->first().capacityValid) {
        invalidateDriveCapacity(*current);
        return;
    }
    const auto &update = next->first();
    current->name = update.name;
    current->capacityValid = true;
    current->usage = update.usage;
    current->used = update.used;
    current->available = update.available;
    m_driveLastSuccess.insert(identity.mount, m_clock.elapsed());
    m_driveCapacityDirty.insert(identity.mount);
}

void LocalSensors::refreshDriveInventory(DriveStorage::Snapshot live)
{
    QHash<QString, qsizetype> indexByMount;
    for (qsizetype i = 0; i < live.size(); ++i) indexByMount.insert(live.at(i).mount, i);
    for (const auto &old : m_driveReadings) {
        const auto i = indexByMount.value(old.mount, -1);
        auto *match = i < 0 ? nullptr : &live[i];
        if (!match || !DriveIdentity(old).matches(*match)) {
            resetDriveBaseline(old.mount);
            m_driveNextProbe.remove(old.mount);
            m_driveLastSuccess.remove(old.mount);
            m_driveCapacityDirty.remove(old.mount);
        } else {
            match->name = old.name;
            match->capacityValid = old.capacityValid;
            match->usage = old.usage; match->used = old.used; match->available = old.available;
        }
    }
    m_driveReadings = std::move(live);
}

bool LocalSensors::canStartDriveProbe(const DriveStorage::Reading &reading) const
{
    bool hasObsoleteWorker = false;
    for (const auto &job : m_driveJobs) {
        if (job.identity.mount != reading.mount) continue;
        // Only one timed-out worker for a different identity may overlap a replacement.
        if (hasObsoleteWorker || job.identity.matches(reading) || !job.probe->timedOut()) return false;
        hasObsoleteWorker = true;
    }
    return true;
}

void LocalSensors::sampleDriveCapacity(qint64 now)
{
    std::erase_if(m_driveJobs, [](const DriveJob &job) { return !job.probe->busy(); });
    // Old readings expire even when all global slots are occupied. Never
    // pretend stale data is current just because no replacement can start.
    for (auto &r : m_driveReadings) {
        if (r.capacityValid && now - m_driveLastSuccess.value(r.mount, -DriveStorage::CapacityMaxAgeMs)
            >= DriveStorage::CapacityMaxAgeMs) invalidateDriveCapacity(r);
    }
    // Oldest due mount first; equal deadlines preserve inventory order. Do
    // not queue unbounded requests or retry a still-held mount identity.
    while (m_driveJobs.size() < size_t(DriveStorage::MaxWorkers)) {
        const DriveStorage::Reading *chosen = nullptr;
        for (const auto &r : m_driveReadings) {
            if (m_driveNextProbe.value(r.mount, 0) > now) continue;
            if (!canStartDriveProbe(r)) continue;
            if (!chosen || m_driveNextProbe.value(r.mount, 0) < m_driveNextProbe.value(chosen->mount, 0))
                chosen = &r;
        }
        if (!chosen) break;
        const DriveIdentity identity(*chosen);
        auto probe = std::make_unique<DriveProbe>(QCoreApplication::applicationFilePath(),
            QStringList{QString::fromLatin1(DriveStorage::ProbeArgument), identity.mount, identity.mountId});
        const auto handleReply = [this, identity](const QByteArray &reply) {
            applyDriveReply(identity, reply, m_readDriveInventory());
        };
        connect(probe.get(), &DriveProbe::completed, this, handleReply);
        connect(probe.get(), &DriveProbe::failed, this, [handleReply] { handleReply({}); });
        if (!probe->start()) {
            m_driveNextProbe.insert(identity.mount, now + 1000);
            break; // no shared slot; retry on next tick without starving other paths
        }
        m_driveNextProbe.insert(identity.mount, now + DriveStorage::ScanIntervalMs);
        m_driveJobs.push_back({identity, std::move(probe)});
    }
}

void LocalSensors::sampleDrives(qint64 now)
{
    // Inventory and throughput come from kernel metadata, even while all workers are held.
    if (auto live = m_readDriveInventory()) refreshDriveInventory(std::move(*live));
    sampleDriveCapacity(now);

    QVariantList volumes;
    QStringList mounts;
    for (const auto &reading : m_driveReadings) {
        const auto &mount = reading.mount;
        const bool root = mount == QLatin1String("/");
        const QString fullName = reading.name;
        if (reading.listed) {
            volumes.append(QVariantMap{{"mount", mount}, {"name", fullName},
                                       {"device", reading.device}, {"filesystem", reading.filesystem}});
            mounts.append(mount);
        }
        const QString prefix = root ? QStringLiteral("disk.") :
            QStringLiteral("disk.volume.") + QString::fromLatin1(mount.toUtf8().toBase64(
                QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)) + QLatin1Char('.');
        const QString usageId = prefix + (root ? QStringLiteral("root") : QStringLiteral("usage"));
        if (reading.capacityValid && m_driveCapacityDirty.contains(mount)) {
            put(usageId, "Disk", root ? "Root filesystem used" : "Usage",
                fmt(reading.usage, "%"), true, reading.usage, mount, fullName);
            put(prefix + "used", "Disk", "Used space", fmt(reading.used, " GiB"), true, reading.used, mount, fullName);
            put(prefix + "available", "Disk", "Available space", fmt(reading.available, " GiB"), true, reading.available, mount, fullName);
        } else if (reading.capacityValid) {
            // The latest capacity is still valid, but do not fabricate 1 Hz
            // history samples between real filesystem scans.
            m_sampledIds.insert(usageId);
            m_sampledIds.insert(prefix + "used");
            m_sampledIds.insert(prefix + "available");
        } else {
            // A newly discovered but stalled volume remains selectable and
            // visibly unavailable, even before its first successful capacity read.
            const auto unavailable = [&](const QString &id, const QString &label) {
                if (!m_ids.contains(id) || m_items.at(m_ids.value(id)).available
                    || m_items.at(m_ids.value(id)).driveLabel != fullName)
                    put(id, "Disk", label, "Unavailable", false, std::nullopt, mount, fullName);
            };
            unavailable(usageId, root ? QStringLiteral("Root filesystem used") : QStringLiteral("Usage"));
            unavailable(prefix + "used", QStringLiteral("Used space"));
            unavailable(prefix + "available", QStringLiteral("Available space"));
        }

        // Keep the original one-second throughput and 512-byte sector units.
        // Only read kernel block counters, not the mounted filesystem itself.
        const auto &dev = reading.block;
        const auto current = dev.isEmpty() ? ProcParsing::DiskCounters{} :
            ProcParsing::diskCounters(readOnly(QStringLiteral("/sys/dev/block/") + dev + "/stat"));
        sampleVolumeIo(reading, prefix, current, now);
    }
    m_driveCapacityDirty.clear();
    if (volumes != m_driveVolumes) {
        m_driveVolumes = volumes;
        m_driveMounts = mounts;
        Q_EMIT drivesChanged();
    }
    // Root metrics use fixed IDs even when the filesystem is filtered out.
    QStringList active = mounts;
    if (std::any_of(m_driveReadings.cbegin(), m_driveReadings.cend(), [](const auto &r) {
        return r.mount == QLatin1String("/");
    }) && !active.contains(QStringLiteral("/"))) active.append(QStringLiteral("/"));
    pruneMissingVolumeSensors(active);
}

void LocalSensors::sampleVolumeIo(const DriveStorage::Reading &reading, const QString &prefix,
                                  const ProcParsing::DiskCounters &current, qint64 now)
{
    const auto &mount = reading.mount;
    if (!current.valid) {
        m_previousVolumeIo.remove(mount);
        m_previousVolumeIoTime.remove(mount);
        m_previousVolumeDevice.remove(mount);
        return;
    }
    const auto previous = m_previousVolumeIo.value(mount);
    const qint64 prevTime = m_previousVolumeIoTime.value(mount, -1);
    if (previous.valid && m_previousVolumeDevice.value(mount) == reading.block && now > prevTime
        && current.readSectors >= previous.readSectors
        && current.writeSectors >= previous.writeSectors) {
        const double seconds = static_cast<double>(now - prevTime) / 1000.0;
        const double readRate = static_cast<double>(current.readSectors - previous.readSectors) * 0.5 / seconds;
        const double writeRate = static_cast<double>(current.writeSectors - previous.writeSectors) * 0.5 / seconds;
        put(prefix + "read", "Disk", "Read rate", RateUnits::formatKiBPerSecond(readRate), true, readRate, mount, reading.name);
        put(prefix + "write", "Disk", "Write rate", RateUnits::formatKiBPerSecond(writeRate), true, writeRate, mount, reading.name);
    }
    m_previousVolumeIo.insert(mount, current);
    m_previousVolumeIoTime.insert(mount, now);
    m_previousVolumeDevice.insert(mount, reading.block);
}
