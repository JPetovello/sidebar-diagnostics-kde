#include "ProcParsing.h"

namespace ProcParsing {

namespace {
CpuTotals parseCpuLine(const QList<QByteArray> &parts)
{
    if (parts.size() < 5) return {};
    CpuTotals counters;
    // guest and guest_nice are already counted in user and nice.
    for (int i = 1; i < parts.size() && i <= 8; ++i) {
        bool ok = false;
        const quint64 value = parts[i].toULongLong(&ok);
        if (!ok) return {};
        counters.total += value;
        if (i == 4 || i == 5) counters.idle += value;
    }
    counters.valid = counters.total > 0;
    return counters;
}
}

CpuSnapshot cpuSnapshot(const QByteArray &procStat)
{
    CpuSnapshot snapshot;
    bool aggregateSeen = false;
    for (const QByteArray &line : procStat.split('\n')) {
        if (!line.startsWith("cpu")) continue;
        const auto parts = line.simplified().split(' ');
        if (parts[0] == "cpu") {
            if (!aggregateSeen) snapshot.aggregate = parseCpuLine(parts);
            aggregateSeen = true;
            continue;
        }
        bool ok = false;
        const int index = parts[0].mid(3).toInt(&ok);
        if (!ok || index < 0 || index > 65535) continue;
        const auto counters = parseCpuLine(parts);
        if (counters.valid) snapshot.cores.insert(index, counters);
    }
    return snapshot;
}

CpuTotals cpuTotals(const QByteArray &procStat) { return cpuSnapshot(procStat).aggregate; }
QHash<int, CpuTotals> perCoreCpuTotals(const QByteArray &procStat) { return cpuSnapshot(procStat).cores; }

DiskCounters diskCounters(const QByteArray &sysfsStat)
{
    const QList<QByteArray> counters = sysfsStat.simplified().split(' ');
    if (counters.size() < 7) return {};
    DiskCounters result;
    bool okRead = false, okWrite = false;
    result.readSectors = counters[2].toULongLong(&okRead);
    result.writeSectors = counters[6].toULongLong(&okWrite);
    result.valid = okRead && okWrite;
    return result;
}

Memory memory(const QByteArray &procMeminfo)
{
    Memory result;
    bool foundTotal = false;
    bool foundAvailable = false;
    bool foundSwapTotal = false;
    bool foundSwapFree = false;
    for (const QByteArray &line : procMeminfo.split('\n')) {
        const QList<QByteArray> parts = line.simplified().split(' ');
        if (parts.size() < 2) {
            continue;
        }
        bool ok = false;
        if (parts[0] == "MemTotal:") {
            result.totalKiB = parts[1].toULongLong(&ok);
            foundTotal = ok;
        } else if (parts[0] == "MemAvailable:") {
            result.availableKiB = parts[1].toULongLong(&ok);
            foundAvailable = ok;
        } else if (parts[0] == "Cached:") {
            result.cachedKiB = parts[1].toULongLong(&ok);
            result.hasCache = ok;
        } else if (parts[0] == "SwapTotal:") {
            result.swapTotalKiB = parts[1].toULongLong(&ok);
            foundSwapTotal = ok;
        } else if (parts[0] == "SwapFree:") {
            result.swapFreeKiB = parts[1].toULongLong(&ok);
            foundSwapFree = ok;
        }
    }
    result.valid = foundTotal && foundAvailable && result.totalKiB > 0
                   && result.availableKiB <= result.totalKiB;
    result.hasSwap = foundSwapTotal && foundSwapFree
                     && result.swapFreeKiB <= result.swapTotalKiB;
    return result;
}

QList<NetworkCounters> network(const QByteArray &procNetDev)
{
    QList<NetworkCounters> result;
    for (const QByteArray &line : procNetDev.split('\n')) {
        const qsizetype colon = line.indexOf(':');
        if (colon < 0) {
            continue; // includes the two header lines
        }
        const QString name = QString::fromUtf8(line.left(colon).trimmed());
        if (name.isEmpty() || name == QLatin1String("lo")) {
            continue;
        }
        const QList<QByteArray> counters = line.mid(colon + 1).simplified().split(' ');
        if (counters.size() < 16) {
            continue;
        }
        bool okRx = false;
        bool okTx = false;
        const quint64 rxBytes = counters[0].toULongLong(&okRx);
        const quint64 txBytes = counters[8].toULongLong(&okTx);
        if (okRx && okTx) {
            result.append({name, rxBytes, txBytes});
        }
    }
    return result;
}

} // namespace ProcParsing
