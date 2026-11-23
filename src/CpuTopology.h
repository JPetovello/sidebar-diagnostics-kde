#pragma once

#include <QString>
#include <QStringList>

// Hardware inventory: never infer that every core has two threads.
// Physical-core numbers are left unknown if the kernel's topology is incomplete.
struct CpuTopology {
    QString vendor = QStringLiteral("Unknown");
    QString model = QStringLiteral("Processor");
    QString architecture;
    int logicalProcessors = 0;
    int physicalCores = 0;
    int packages = 0;
    int minimumThreadsPerCore = 0;
    int maximumThreadsPerCore = 0;
    QStringList logicalProcessorIds;  // Stable /proc/stat cpuN identifiers.

    QString threadsDescription() const;

    // Paths can be replaced by test fixtures; normal runtime uses read-only
    // /proc/cpuinfo and /sys/devices/system/cpu.
    static CpuTopology detect(const QString &cpuInfoPath = QStringLiteral("/proc/cpuinfo"),
                              const QString &sysCpuRoot = QStringLiteral("/sys/devices/system/cpu"));
};
