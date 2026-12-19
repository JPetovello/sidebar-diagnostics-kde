#include "CpuTopology.h"

#include <QDir>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QSysInfo>

#include <algorithm>
#include <limits>

namespace {
constexpr int MaxCpuId = 65535;

QString readValue(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).trimmed() : QString{};
}

bool readInteger(const QString &path, int &value)
{
    bool ok = false;
    const int result = readValue(path).toInt(&ok);
    if (ok && result >= 0) value = result;
    return ok && result >= 0;
}

QSet<int> parseCpuList(const QString &text)
{
    QSet<int> result;
    const auto entries = text.split(QLatin1Char(','), Qt::SkipEmptyParts);
    static const QRegularExpression range(QStringLiteral(R"(^\s*(\d+)(?:-(\d+))?\s*$)"));
    for (const auto &entry : entries) {
        const auto m = range.match(entry);
        if (!m.hasMatch()) continue;
        bool startOk = false, endOk = false;
        const int first = m.captured(1).toInt(&startOk);
        const int last = m.captured(2).isEmpty() ? first : m.captured(2).toInt(&endOk);
        if (m.captured(2).isEmpty()) endOk = true;
        // Bounded parsing; don't allocate an enormous list from malformed input.
        if (!startOk || !endOk || first < 0 || last < first || last > MaxCpuId) continue;
        for (int cpu = first; cpu <= last; ++cpu) result.insert(cpu);
    }
    return result;
}

struct ProcEntry {
    int package = -1;
    int core = -1;
};
} // namespace

QString CpuTopology::threadsDescription() const
{
    if (minimumThreadsPerCore == 0) return QStringLiteral("Unavailable");
    if (minimumThreadsPerCore == maximumThreadsPerCore)
        return QString::number(minimumThreadsPerCore);
    return QStringLiteral("Mixed (%1–%2)")
        .arg(minimumThreadsPerCore).arg(maximumThreadsPerCore);
}

CpuTopology CpuTopology::detect(const QString &cpuInfoPath, const QString &sysCpuRoot)
{
    CpuTopology result;
    result.architecture = QSysInfo::currentCpuArchitecture();
    const QString cpuinfo = readValue(cpuInfoPath);
    QMap<int, ProcEntry> procEntries;
    const auto blocks = cpuinfo.split(QRegularExpression(QStringLiteral(R"(\n\s*\n)")),
                                      Qt::SkipEmptyParts);
    for (const auto &block : blocks) {
        QMap<QString, QString> fields;
        for (const auto &line : block.split(QLatin1Char('\n'))) {
            const qsizetype colon = line.indexOf(QLatin1Char(':'));
            if (colon >= 0) fields.insert(line.left(colon).trimmed(), line.mid(colon + 1).trimmed());
        }
        if (result.model == QLatin1String("Processor")) {
            const QString name = fields.value(QStringLiteral("model name"),
                                fields.value(QStringLiteral("Hardware")));
            if (!name.isEmpty()) result.model = name;
        }
        if (result.vendor == QLatin1String("Unknown")) {
            const QString raw = fields.value(QStringLiteral("vendor_id"),
                                fields.value(QStringLiteral("CPU implementer"),
                                fields.value(QStringLiteral("vendor"))));
            if (raw == QLatin1String("AuthenticAMD") || raw.contains(QLatin1String("AMD"), Qt::CaseInsensitive))
                result.vendor = QStringLiteral("AMD");
            else if (raw == QLatin1String("GenuineIntel") || raw.contains(QLatin1String("Intel"), Qt::CaseInsensitive))
                result.vendor = QStringLiteral("Intel");
            else if (raw == QLatin1String("0x41")) result.vendor = QStringLiteral("Arm");
            else if (!raw.isEmpty()) result.vendor = raw;
        }
        bool ok = false;
        const int id = fields.value(QStringLiteral("processor")).toInt(&ok);
        if (ok && id >= 0 && id <= MaxCpuId) {
            ProcEntry entry;
            entry.package = fields.value(QStringLiteral("physical id")).toInt(&ok);
            if (!ok) entry.package = -1;
            entry.core = fields.value(QStringLiteral("core id")).toInt(&ok);
            if (!ok) entry.core = -1;
            procEntries.insert(id, entry);
        }
    }
    QSet<int> online = parseCpuList(readValue(sysCpuRoot + QStringLiteral("/online")));
    if (online.isEmpty()) {
        static const QRegularExpression cpuDir(QStringLiteral(R"(^cpu(\d+)$)"));
        const auto dirs = QDir(sysCpuRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const auto &dir : dirs) {
            const auto match = cpuDir.match(dir);
            if (!match.hasMatch()) continue;
            bool ok = false;
            const int cpu = match.captured(1).toInt(&ok);
            if (!ok || cpu < 0 || cpu > MaxCpuId) continue;
            if (readValue(sysCpuRoot + QLatin1Char('/') + dir + QStringLiteral("/online"))
                != QLatin1String("0")) online.insert(cpu);
        }
    }
    if (online.isEmpty()) {
        for (auto it = procEntries.cbegin(); it != procEntries.cend(); ++it)
            online.insert(it.key());
    }
    QList<int> ids = online.values();
    std::sort(ids.begin(), ids.end());
    // Every source bounds IDs to [0, MaxCpuId], so the distinct count fits int.
    result.logicalProcessors = static_cast<int>(ids.size());
    QMap<QString, int> threadsByCore;
    QSet<int> packages;
    bool complete = !ids.isEmpty();
    for (const int id : ids) {
        result.logicalProcessorIds.append(QString::number(id));
        const QString base = sysCpuRoot + QStringLiteral("/cpu%1/topology/").arg(id);
        int package = -1, core = -1;
        bool havePackage = readInteger(base + QStringLiteral("physical_package_id"), package);
        bool haveCore = readInteger(base + QStringLiteral("core_id"), core);
        if ((!havePackage || !haveCore) && procEntries.contains(id)) {
            const auto fallback = procEntries.value(id);
            if (!havePackage && fallback.package >= 0) { package = fallback.package; havePackage = true; }
            if (!haveCore && fallback.core >= 0) { core = fallback.core; haveCore = true; }
        }
        if (!havePackage || !haveCore) { complete = false; continue; }
        packages.insert(package);
        const QString key = QString::number(package) + QLatin1Char(':') + QString::number(core);
        ++threadsByCore[key];
    }
    if (complete && !threadsByCore.isEmpty()) {
        result.physicalCores = static_cast<int>(threadsByCore.size());
        result.packages = static_cast<int>(packages.size());
        result.minimumThreadsPerCore = std::numeric_limits<int>::max();
        for (auto it = threadsByCore.cbegin(); it != threadsByCore.cend(); ++it) {
            result.minimumThreadsPerCore = std::min(result.minimumThreadsPerCore, it.value());
            result.maximumThreadsPerCore = std::max(result.maximumThreadsPerCore, it.value());
        }
    }
    return result;
}
