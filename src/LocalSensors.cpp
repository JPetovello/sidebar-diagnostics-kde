#include "LocalSensors.h"
#include "GpuNaming.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QNetworkInterface>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QVariantMap>
#include <QStringList>

#include <sys/statvfs.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <algorithm>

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
    if (ok) {
        number = parsed;
    }
    return ok;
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
    QString pciName, subsystemName;
    const QString lspci = QStandardPaths::findExecutable(QStringLiteral("lspci"));
    const QString pciAddress = QFileInfo(QDir(devicePath).canonicalPath()).fileName();
    if (!lspci.isEmpty() && !pciAddress.isEmpty()) {
        QProcess query;
        query.start(lspci, {QStringLiteral("-vmm"), QStringLiteral("-s"), pciAddress});
        if (query.waitForFinished(350) && query.exitStatus() == QProcess::NormalExit
            && query.exitCode() == 0) {
            for (const QString &line : QString::fromUtf8(query.readAllStandardOutput()).split('\n')) {
                if (line.startsWith(QLatin1String("Device:")))
                    pciName = line.mid(7).trimmed();
                else if (line.startsWith(QLatin1String("SDevice:")))
                    subsystemName = line.mid(8).trimmed();
            }
        } else if (query.state() != QProcess::NotRunning) {
            query.kill();
            query.waitForFinished(100);
        }
    }
    return GpuNaming::friendlyName(product, pciName, subsystemName, vendor, device);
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
    return parent.isValid() ? 0 : m_items.size();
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
    default: return {};
    }
}

QHash<int, QByteArray> LocalSensors::roleNames() const
{
    return {{CategoryRole, "category"}, {LabelRole, "label"},
            {DisplayRole, "display"}, {AvailableRole, "available"},
            {HistoryRole, "history"}, {HistoryTimeRole, "historyTimes"},
            {SensorIdRole, "sensorId"},
            {DriveMountRole, "driveMount"}, {DriveLabelRole, "driveLabel"}};
}

void LocalSensors::put(const QString &id, const QString &category, const QString &label,
                       const QString &display, bool available, double raw,
                       const QString &driveMount, const QString &driveLabel)
{
    if (!m_ids.contains(id)) {
        const int row = m_items.size();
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
    Item &item = m_items[row];
    item.display = display;
    item.available = available;
    if (!driveMount.isEmpty()) item.driveMount = driveMount;
    if (!driveLabel.isEmpty()) item.driveLabel = driveLabel;
    if (available) {
        item.history.append(raw);
        item.historyTimes.append(m_clock.elapsed());
        // At most 15 minutes of 1 Hz history (plus one endpoint) per metric.
        // Cap by count as well so a misbehaving sensor cannot grow memory.
        if (item.history.size() > 901) {
            item.history.removeFirst();
            item.historyTimes.removeFirst();
        }
    }
    Q_EMIT dataChanged(index(row), index(row),
                       {DisplayRole, AvailableRole, HistoryRole, HistoryTimeRole,
                        DriveMountRole, DriveLabelRole});
}

void LocalSensors::sample()
{
    const QByteArray procStat = readOnly("/proc/stat");
    const auto cpu = ProcParsing::cpuTotals(procStat);
    if (cpu.valid && m_previousCpu.valid && cpu.total > m_previousCpu.total
        && cpu.idle >= m_previousCpu.idle) {
        const double all = static_cast<double>(cpu.total - m_previousCpu.total);
        const double idle = static_cast<double>(cpu.idle - m_previousCpu.idle);
        const double busy = qBound(0.0, 100.0 * (1.0 - idle / all), 100.0);
        put("cpu.load", "CPU", "Total utilization", fmt(busy, "%"), true, busy);
    }
    m_previousCpu = cpu;

    // Per-logical-CPU utilization, opt-in in Monitoring to avoid 32 default rows.
    const auto cores = ProcParsing::perCoreCpuTotals(procStat);
    QList<int> coreNumbers = cores.keys();
    std::sort(coreNumbers.begin(), coreNumbers.end());
    for (const int coreIndex : coreNumbers) {
        const auto &current = cores[coreIndex];
        const auto previous = m_previousCores.value(coreIndex);
        if (!previous.valid || current.total <= previous.total || current.idle < previous.idle)
            continue;
        const double elapsed = static_cast<double>(current.total - previous.total);
        const double idle = static_cast<double>(current.idle - previous.idle);
        const double busy = qBound(0.0, 100.0 * (1.0 - idle / elapsed), 100.0);
        put(QStringLiteral("cpu.core.%1").arg(coreIndex), "CPU",
            QStringLiteral("Logical CPU %1").arg(coreIndex), fmt(busy, "%"), true, busy);
    }
    m_previousCores = cores;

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

    const auto mem = ProcParsing::memory(readOnly("/proc/meminfo"));
    if (mem.valid) {
        const double used = static_cast<double>(mem.totalKiB - mem.availableKiB);
        const double percent = 100.0 * used / static_cast<double>(mem.totalKiB);
        put("memory.load", "RAM", "Memory used",
            QStringLiteral("%1 GiB / %2 GiB (%3%)")
                .arg(used / (1024.0 * 1024.0), 0, 'f', 1)
                .arg(mem.totalKiB / (1024.0 * 1024.0), 0, 'f', 1)
                .arg(percent, 0, 'f', 1), true, percent);
        const double availableGiB = mem.availableKiB / (1024.0 * 1024.0);
        put("memory.available", "RAM", "Available memory",
            fmt(availableGiB, " GiB"), true, availableGiB);
    }

    struct statvfs volume = {};
    if (::statvfs("/", &volume) == 0 && volume.f_blocks > 0) {
        const double capacity = static_cast<double>(volume.f_blocks);
        const double available = static_cast<double>(volume.f_bavail);
        const double usedPercent = qBound(0.0, (1.0 - available / capacity) * 100.0, 100.0);
        put("disk.root", "Disk", "Root filesystem used", fmt(usedPercent, "%"),
            true, usedPercent, "/", "Root filesystem (/)");
        const double blocksToGiB = static_cast<double>(volume.f_frsize) / 1073741824.0;
        const double usedGiB = (capacity - static_cast<double>(volume.f_bfree)) * blocksToGiB;
        const double availableGiB = available * blocksToGiB;
        put("disk.used", "Disk", "Used space", fmt(usedGiB, " GiB"), true, usedGiB, "/", "Root filesystem (/)");
        put("disk.available", "Disk", "Available space", fmt(availableGiB, " GiB"), true, availableGiB, "/", "Root filesystem (/)");
    }

    sampleGpu();
    sampleCpuTemperature();

    const qint64 now = m_clock.elapsed();
    sampleRootIo(now);
    sampleVolumes(now);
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
    for (const auto &adapter : adapters) {
        const QString &name = adapter.interfaceName;
        const QString category = QStringLiteral("Network · ") + name;
        if (m_previousNetwork.contains(name) && m_previousNetTime >= 0
            && now > m_previousNetTime) {
            const auto prior = m_previousNetwork.value(name);
            if (adapter.rxBytes >= prior.rxBytes && adapter.txBytes >= prior.txBytes) {
                const double elapsedSeconds = (now - m_previousNetTime) / 1000.0;
                const double rx = (adapter.rxBytes - prior.rxBytes) / 1024.0 / elapsedSeconds;
                const double tx = (adapter.txBytes - prior.txBytes) / 1024.0 / elapsedSeconds;
                put("network." + name + ".rx", category, "Download", fmt(rx, " KiB/s"), true, rx);
                put("network." + name + ".tx", category, "Upload", fmt(tx, " KiB/s"), true, tx);
            }
        } else {
            put("network." + name + ".rx", category, "Download", "Sampling…", false);
            put("network." + name + ".tx", category, "Upload", "Sampling…", false);
        }
        const auto iface = QNetworkInterface::interfaceFromName(name);
        for (const auto &entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.ip().isNull()) {
                put("network." + name + ".ipv4", category, "Local IPv4", entry.ip().toString(), true);
                break;
            }
        }
        m_previousNetwork.insert(name, adapter);
    }
    m_previousNetTime = now;
}

void LocalSensors::sampleGpu()
{
    const QStringList entries = QDir("/sys/class/drm").entryList(QDir::AllEntries | QDir::System | QDir::NoDotAndDotDot);
    static const QRegularExpression cardName("^card[0-9]+$");
    for (const QString &card : entries) {
        if (!cardName.match(card).hasMatch()) {
            continue;
        }
        const QString devicePath = QStringLiteral("/sys/class/drm/") + card + "/device/";
        double busy = 0.0;
        if (!readNumber(devicePath + "gpu_busy_percent", busy)) {
            continue; // A non-AMD or unsupported GPU is not an error.
        }
        if (m_gpuModelName.isEmpty()) {
            m_gpuModelName = gpuNameFromSystem(devicePath);
            m_gpuHardwareId = gpuHardwareIdFromSystem(devicePath);
            Q_EMIT hardwareNamesChanged();
        }
        busy = qBound(0.0, busy, 100.0);
        put("gpu.load", "GPU", "GPU utilization", fmt(busy, "%"), true, busy);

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
        return; // Initial prototype: the first readable DRM GPU.
    }
}

void LocalSensors::sampleCpuTemperature()
{
    const QString root = "/sys/class/hwmon/";
    const QStringList dirs = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    bool foundTemperature = false, foundVoltage = false, foundFan = false;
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
        if (!foundFan) {
            for (int i = 1; i <= 16; ++i) {
                const QString prefix = QStringLiteral("fan%1_").arg(i);
                const QString label = QString::fromLatin1(readOnly(base + prefix + "label")).trimmed();
                if (!label.contains(QLatin1String("CPU"), Qt::CaseInsensitive)
                    && !label.contains(QLatin1String("processor"), Qt::CaseInsensitive))
                    continue;
                double rpm = 0.0;
                if (readNumber(base + prefix + "input", rpm) && rpm >= 0 && rpm < 50000) {
                    put("cpu.fan", "CPU", "CPU fan", fmt(rpm, " RPM", 0), true, rpm);
                    foundFan = true;
                    break;
                }
            }
        }
    }
}

void LocalSensors::sampleRootIo(qint64 now)
{
    struct stat root = {};
    if (::stat("/", &root) != 0) return;
    const QString blockId = QStringLiteral("%1:%2").arg(major(root.st_dev)).arg(minor(root.st_dev));
    const auto reading = ProcParsing::diskCounters(readOnly(QStringLiteral("/sys/dev/block/")
                                                              + blockId + QStringLiteral("/stat")));
    if (!reading.valid) return; // e.g. btrfs virtual device without block I/O mapping
    if (m_previousRootIo.valid && blockId == m_previousRootDevice
        && now > m_previousRootIoTime
        && reading.readSectors >= m_previousRootIo.readSectors
        && reading.writeSectors >= m_previousRootIo.writeSectors) {
        const double seconds = (now - m_previousRootIoTime) / 1000.0;
        // Linux block sector accounting uses 512-byte sectors.
        const double readKiBps = (reading.readSectors - m_previousRootIo.readSectors) * 0.5 / seconds;
        const double writeKiBps = (reading.writeSectors - m_previousRootIo.writeSectors) * 0.5 / seconds;
        put("disk.read", "Disk", "Read rate", fmt(readKiBps, " KiB/s"), true, readKiBps, "/", "Root filesystem (/)");
        put("disk.write", "Disk", "Write rate", fmt(writeKiBps, " KiB/s"), true, writeKiBps, "/", "Root filesystem (/)");
    }
    m_previousRootIo = reading;
    m_previousRootIoTime = now;
    m_previousRootDevice = blockId;
}


void LocalSensors::sampleVolumes(qint64 now)
{
    QVariantList volumes;
    QStringList mounts;
    static const QSet<QString> virtualTypes = {
        QStringLiteral("proc"), QStringLiteral("sysfs"), QStringLiteral("devtmpfs"),
        QStringLiteral("tmpfs"), QStringLiteral("devpts"), QStringLiteral("cgroup"),
        QStringLiteral("cgroup2"), QStringLiteral("overlay"), QStringLiteral("squashfs"),
        QStringLiteral("mqueue"), QStringLiteral("securityfs"), QStringLiteral("debugfs"),
        QStringLiteral("tracefs"), QStringLiteral("configfs"), QStringLiteral("fusectl"),
        QStringLiteral("ramfs"), QStringLiteral("autofs")
    };
    for (const QStorageInfo &storage : QStorageInfo::mountedVolumes()) {
        if (!storage.isValid() || !storage.isReady() || storage.bytesTotal() <= 0)
            continue;
        const QString mount = QDir::cleanPath(storage.rootPath());
        if (!mount.startsWith(QLatin1Char('/')) || mounts.contains(mount)
            || virtualTypes.contains(QString::fromLatin1(storage.fileSystemType()).toLower()))
            continue;
        const QString device = QString::fromUtf8(storage.device());
        QString display = storage.displayName().trimmed();
        if (mount == QLatin1String("/")) display = QStringLiteral("Root filesystem");
        if (display.isEmpty() || display == mount) display = device.isEmpty() ? mount : device;
        const QString fullName = display == mount ? mount
            : QStringLiteral("%1 (%2)").arg(display, mount);
        QVariantMap info;
        info.insert(QStringLiteral("mount"), mount);
        info.insert(QStringLiteral("name"), fullName);
        info.insert(QStringLiteral("device"), device);
        info.insert(QStringLiteral("filesystem"), QString::fromLatin1(storage.fileSystemType()));
        volumes.append(info);
        mounts.append(mount);

        if (mount == QLatin1String("/")) continue; // Keep root's original IDs and metrics.
        const QByteArray encoded = mount.toUtf8().toBase64(QByteArray::Base64UrlEncoding
                                                            | QByteArray::OmitTrailingEquals);
        const QString prefix = QStringLiteral("disk.volume.") + QString::fromLatin1(encoded)
                               + QLatin1Char('.');
        const double total = static_cast<double>(storage.bytesTotal());
        const double available = static_cast<double>(storage.bytesAvailable());
        const double usedGiB = (total - static_cast<double>(storage.bytesFree())) / 1073741824.0;
        const double freeGiB = available / 1073741824.0;
        const double percent = qBound(0.0, (total - available) * 100.0 / total, 100.0);
        put(prefix + "usage", "Disk", "Usage", fmt(percent, "%"), true, percent, mount, fullName);
        put(prefix + "used", "Disk", "Used space", fmt(usedGiB, " GiB"), true, usedGiB, mount, fullName);
        put(prefix + "available", "Disk", "Available space", fmt(freeGiB, " GiB"), true, freeGiB, mount, fullName);

        // Only expose I/O when Linux provides counters for this mount's own
        // block device. Network shares and virtual filesystems may have none.
        struct stat infoStat = {};
        if (::stat(mount.toLocal8Bit().constData(), &infoStat) != 0) continue;
        const QString dev = QStringLiteral("%1:%2").arg(major(infoStat.st_dev)).arg(minor(infoStat.st_dev));
        const auto current = ProcParsing::diskCounters(readOnly(QStringLiteral("/sys/dev/block/")
                                                + dev + QStringLiteral("/stat")));
        if (!current.valid) continue;
        const auto previous = m_previousVolumeIo.value(mount);
        const qint64 prevTime = m_previousVolumeIoTime.value(mount, -1);
        if (previous.valid && m_previousVolumeDevice.value(mount) == dev && now > prevTime
            && current.readSectors >= previous.readSectors
            && current.writeSectors >= previous.writeSectors) {
            const double seconds = (now - prevTime) / 1000.0;
            const double readRate = (current.readSectors - previous.readSectors) * 0.5 / seconds;
            const double writeRate = (current.writeSectors - previous.writeSectors) * 0.5 / seconds;
            put(prefix + "read", "Disk", "Read rate", fmt(readRate, " KiB/s"), true, readRate, mount, fullName);
            put(prefix + "write", "Disk", "Write rate", fmt(writeRate, " KiB/s"), true, writeRate, mount, fullName);
        }
        m_previousVolumeIo.insert(mount, current);
        m_previousVolumeIoTime.insert(mount, now);
        m_previousVolumeDevice.insert(mount, dev);
    }
    // Report drives in a deterministic order, root first. A drive removed at
    // runtime vanishes from the selectable inventory and from the sidebar.
    QList<QVariantMap> ordered;
    ordered.reserve(volumes.size());
    for (const QVariant &volume : volumes) ordered.append(volume.toMap());
    std::sort(ordered.begin(), ordered.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const QString ap = a.value(QStringLiteral("mount")).toString();
        const QString bp = b.value(QStringLiteral("mount")).toString();
        if (ap == QLatin1String("/")) return true;
        if (bp == QLatin1String("/")) return false;
        return QString::compare(ap, bp, Qt::CaseInsensitive) < 0;
    });
    volumes.clear(); mounts.clear();
    for (const QVariantMap &vol : ordered) {
        volumes.append(vol);
        mounts.append(vol.value(QStringLiteral("mount")).toString());
    }
    if (volumes != m_driveVolumes) {
        m_driveVolumes = volumes;
        m_driveMounts = mounts;
        Q_EMIT drivesChanged();
    }
}
