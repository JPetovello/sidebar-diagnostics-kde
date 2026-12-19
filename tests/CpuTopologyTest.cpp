#include "CpuTopology.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

namespace {
void writeFile(const QString &path, const QByteArray &data)
{
    const QFileInfo info(path);
    QVERIFY(QDir().mkpath(info.absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(data), data.size());
}

void writeCpu(const QString &root, int cpu, int package, int core)
{
    const QString base = root + QStringLiteral("/cpu%1/topology/").arg(cpu);
    writeFile(base + QStringLiteral("physical_package_id"), QByteArray::number(package) + '\n');
    writeFile(base + QStringLiteral("core_id"), QByteArray::number(core) + '\n');
}
} // namespace

class CpuTopologyTest final : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void amdSixteenCoresThirtyTwoThreads();
    void intelMixedThreadTopology();
    void twentyFourCoresFortyEightThreads();
    void doesNotInventPhysicalCores();
    void sparseLogicalProcessorIds();
    void directoryFallbackRejectsInvalidCpuIds();
};

void CpuTopologyTest::amdSixteenCoresThirtyTwoThreads()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sys = dir.filePath(QStringLiteral("sys"));
    writeFile(dir.filePath(QStringLiteral("cpuinfo")),
              "processor : 0\n" "vendor_id : AuthenticAMD\n"
              "model name : AMD Ryzen 9 5950X 16-Core Processor\n\n");
    writeFile(sys + QStringLiteral("/online"), "0-31\n");
    for (int i = 0; i < 32; ++i) writeCpu(sys, i, 0, i / 2);
    const auto cpu = CpuTopology::detect(dir.filePath(QStringLiteral("cpuinfo")), sys);
    QCOMPARE(cpu.vendor, QStringLiteral("AMD"));
    QCOMPARE(cpu.logicalProcessors, 32);
    QCOMPARE(cpu.physicalCores, 16);
    QCOMPARE(cpu.packages, 1);
    QCOMPARE(cpu.minimumThreadsPerCore, 2);
    QCOMPARE(cpu.maximumThreadsPerCore, 2);
    QCOMPARE(cpu.logicalProcessorIds.size(), 32);
    QCOMPARE(cpu.logicalProcessorIds.first(), QStringLiteral("0"));
    QCOMPARE(cpu.logicalProcessorIds.last(), QStringLiteral("31"));
}

void CpuTopologyTest::intelMixedThreadTopology()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sys = dir.filePath(QStringLiteral("sys"));
    writeFile(dir.filePath(QStringLiteral("cpuinfo")),
              "processor : 0\n" "vendor_id : GenuineIntel\n"
              "model name : Intel Core Ultra Test CPU\n\n");
    writeFile(sys + QStringLiteral("/online"), "0-5\n");
    for (int i = 0; i < 6; ++i) {
        const int core = i < 4 ? i / 2 : i - 2;
        writeCpu(sys, i, 0, core);
    }
    const auto cpu = CpuTopology::detect(dir.filePath(QStringLiteral("cpuinfo")), sys);
    QCOMPARE(cpu.vendor, QStringLiteral("Intel"));
    QCOMPARE(cpu.logicalProcessors, 6);
    QCOMPARE(cpu.physicalCores, 4);
    QCOMPARE(cpu.minimumThreadsPerCore, 1);
    QCOMPARE(cpu.maximumThreadsPerCore, 2);
    QCOMPARE(cpu.threadsDescription(), QStringLiteral("Mixed (1–2)"));
}

void CpuTopologyTest::twentyFourCoresFortyEightThreads()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sys = dir.filePath(QStringLiteral("sys"));
    writeFile(dir.filePath(QStringLiteral("cpuinfo")),
              "processor : 0\n" "vendor_id : GenuineIntel\n" "model name : Test CPU\n\n");
    writeFile(sys + QStringLiteral("/online"), "0-47\n");
    for (int i = 0; i < 48; ++i) writeCpu(sys, i, 0, i / 2);
    const auto cpu = CpuTopology::detect(dir.filePath(QStringLiteral("cpuinfo")), sys);
    QCOMPARE(cpu.physicalCores, 24);
    QCOMPARE(cpu.logicalProcessors, 48);
    QCOMPARE(cpu.minimumThreadsPerCore, 2);
    QCOMPARE(cpu.maximumThreadsPerCore, 2);
}

void CpuTopologyTest::doesNotInventPhysicalCores()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sys = dir.filePath(QStringLiteral("sys"));
    writeFile(dir.filePath(QStringLiteral("cpuinfo")),
              "processor : 0\n" "vendor_id : GenuineIntel\n"
              "model name : Virtualized CPU\n\n");
    writeFile(sys + QStringLiteral("/online"), "0-7\n");
    const auto cpu = CpuTopology::detect(dir.filePath(QStringLiteral("cpuinfo")), sys);
    QCOMPARE(cpu.logicalProcessors, 8);
    QCOMPARE(cpu.physicalCores, 0); // Unknown is not 4 cores by assumption.
    QCOMPARE(cpu.threadsDescription(), QStringLiteral("Unavailable"));
}

void CpuTopologyTest::sparseLogicalProcessorIds()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sys = dir.filePath(QStringLiteral("sys"));
    writeFile(dir.filePath(QStringLiteral("cpuinfo")),
              "processor : 0\n" "vendor_id : AuthenticAMD\n"
              "model name : Processor\n\n");
    writeFile(sys + QStringLiteral("/online"), "0,2,7\n");
    writeCpu(sys, 0, 0, 0);
    writeCpu(sys, 2, 0, 1);
    writeCpu(sys, 7, 0, 1);
    const auto cpu = CpuTopology::detect(dir.filePath(QStringLiteral("cpuinfo")), sys);
    QCOMPARE(cpu.logicalProcessorIds, (QStringList{QStringLiteral("0"),
                         QStringLiteral("2"), QStringLiteral("7")}));
    QCOMPARE(cpu.logicalProcessors, 3);
    QCOMPARE(cpu.physicalCores, 2);
    QCOMPARE(cpu.minimumThreadsPerCore, 1);
    QCOMPARE(cpu.maximumThreadsPerCore, 2);
}

void CpuTopologyTest::directoryFallbackRejectsInvalidCpuIds()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sys = dir.filePath(QStringLiteral("sys"));
    writeCpu(sys, 65535, 3, 2);
    writeCpu(sys, 65536, 4, 3);
    QVERIFY(QDir().mkpath(sys + QStringLiteral("/cpu99999999999999999999")));

    const auto cpu = CpuTopology::detect(dir.filePath(QStringLiteral("cpuinfo")), sys);
    QCOMPARE(cpu.logicalProcessorIds, QStringList{QStringLiteral("65535")});
    QCOMPARE(cpu.logicalProcessors, 1);
    QCOMPARE(cpu.physicalCores, 1);
    QCOMPARE(cpu.packages, 1);
    QCOMPARE(cpu.threadsDescription(), QStringLiteral("1"));
}

QTEST_GUILESS_MAIN(CpuTopologyTest)
#include "CpuTopologyTest.moc"
