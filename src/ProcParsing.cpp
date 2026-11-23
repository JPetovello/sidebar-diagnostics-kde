#include "ProcParsing.h"

namespace ProcParsing {

CpuTotals cpuTotals(const QByteArray &procStat)
{
    for (const QByteArray &line : procStat.split('\n')) {
        if (!line.startsWith("cpu ")) {
            continue;
        }
        const QList<QByteArray> parts = line.simplified().split(' ');
        if (parts.size() < 5) {
            return {};
        }
        CpuTotals result;
        // Count only the first eight counters: guest/guest_nice already appear
        // in user/nice and must not be counted twice.
        for (int i = 1; i < parts.size() && i <= 8; ++i) {
            bool ok = false;
            const quint64 value = parts[i].toULongLong(&ok);
            if (!ok) {
                return {};
            }
            result.total += value;
            if (i == 4 || i == 5) {
                result.idle += value; // idle + iowait
            }
        }
        result.valid = result.total > 0;
        return result;
    }
    return {};
}

QHash<int, CpuTotals> perCoreCpuTotals(const QByteArray &procStat)
{
    QHash<int, CpuTotals> result;
    for (const QByteArray &line : procStat.split('\n')) {
        const QList<QByteArray> parts = line.simplified().split(' ');
        if (parts.size() < 5 || !parts[0].startsWith("cpu") || parts[0] == "cpu")
            continue;
        bool indexOk = false;
        const int cpuIndex = parts[0].mid(3).toInt(&indexOk);
        if (!indexOk || cpuIndex < 0 || cpuIndex > 4096) continue;
        CpuTotals counters;
        bool valid = true;
        for (int i = 1; i < parts.size() && i <= 8; ++i) {
            bool ok = false;
            const quint64 value = parts[i].toULongLong(&ok);
            if (!ok) { valid = false; break; }
            counters.total += value;
            if (i == 4 || i == 5) counters.idle += value;
        }
        counters.valid = valid && counters.total > 0;
        if (counters.valid) result.insert(cpuIndex, counters);
    }
    return result;
}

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
        }
    }
    result.valid = foundTotal && foundAvailable && result.totalKiB > 0
                   && result.availableKiB <= result.totalKiB;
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
