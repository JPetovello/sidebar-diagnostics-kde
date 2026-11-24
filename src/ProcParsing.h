#pragma once

#include <QByteArray>
#include <QList>
#include <QHash>
#include <QString>
#include <QtGlobal>

namespace ProcParsing {

struct CpuTotals {
    quint64 total = 0;
    quint64 idle = 0;
    bool valid = false;
};

struct DiskCounters {
    quint64 readSectors = 0;
    quint64 writeSectors = 0;
    bool valid = false;
};

struct Memory {
    quint64 totalKiB = 0;
    quint64 availableKiB = 0;
    quint64 cachedKiB = 0;
    quint64 swapTotalKiB = 0;
    quint64 swapFreeKiB = 0;
    bool hasCache = false;
    bool hasSwap = false;
    bool valid = false;
};

struct NetworkCounters {
    QString interfaceName;
    quint64 rxBytes = 0;
    quint64 txBytes = 0;
};

struct CpuSnapshot {
    CpuTotals aggregate;
    QHash<int, CpuTotals> cores;
};
CpuSnapshot cpuSnapshot(const QByteArray &procStat);
CpuTotals cpuTotals(const QByteArray &procStat);
QHash<int, CpuTotals> perCoreCpuTotals(const QByteArray &procStat);
DiskCounters diskCounters(const QByteArray &sysfsStat);
Memory memory(const QByteArray &procMeminfo);
QList<NetworkCounters> network(const QByteArray &procNetDev);

} // namespace ProcParsing
