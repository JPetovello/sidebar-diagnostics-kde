#include "ProcParsing.h"
#include <QtTest>

class ProcParsingTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void cpuTotalsDoNotDoubleCountGuestTime()
    {
        const auto cpu = ProcParsing::cpuTotals("cpu 100 20 30 400 50 2 3 4 10 5\n");
        QVERIFY(cpu.valid);
        QCOMPARE(cpu.total, quint64(609));
        QCOMPARE(cpu.idle, quint64(450));
    }
    void cpuRejectsBrokenInput()
    {
        QVERIFY(!ProcParsing::cpuTotals("cpu one 2 3 4\n").valid);
        QVERIFY(!ProcParsing::cpuTotals("not cpu\n").valid);
    }
    void cpuCoreLoadsAreIndividuallyParsed()
    {
        const auto cores = ProcParsing::perCoreCpuTotals(
            "cpu 10 0 10 80 0 0 0 0 0 0\n"
            "cpu0 10 0 10 80 0 0 0 0 0 0\n"
            "cpu1 5 0 5 90 0 0 0 0 0 0\n"
            "cpuX 1 1 1 1\n");
        QCOMPARE(cores.size(), 2);
        QVERIFY(cores[0].valid);
        QCOMPARE(cores[0].total, quint64(100));
        QCOMPARE(cores[1].idle, quint64(90));
    }
    void blockIoSectorsParsed()
    {
        const auto sample = ProcParsing::diskCounters("100 0 420 5 50 0 220 10 0 0 0");
        QVERIFY(sample.valid);
        QCOMPARE(sample.readSectors, quint64(420));
        QCOMPARE(sample.writeSectors, quint64(220));
        QVERIFY(!ProcParsing::diskCounters("invalid input").valid);
    }
    void memoryFromProc()
    {
        const auto mem = ProcParsing::memory("MemTotal: 32768 kB\nMemFree: 512 kB\nMemAvailable: 8192 kB\n");
        QVERIFY(mem.valid);
        QCOMPARE(mem.totalKiB, quint64(32768));
        QCOMPARE(mem.availableKiB, quint64(8192));
    }
    void memoryRejectsMissingOrInvalidValues()
    {
        QVERIFY(!ProcParsing::memory("MemTotal: 32768 kB\n").valid);
        QVERIFY(!ProcParsing::memory("MemTotal: 128 kB\nMemAvailable: 256 kB\n").valid);
    }
    void networkExtractsPerInterfaceCounters()
    {
        const auto list = ProcParsing::network(
            "Inter-| Receive | Transmit\n"
            " face |bytes packets errs drop fifo frame compressed multicast|bytes packets errs drop fifo colls carrier compressed\n"
            "    lo: 90 0 0 0 0 0 0 0 100 0 0 0 0 0 0 0\n"
            "enp4s0: 12345 0 0 0 0 0 0 0 67890 0 0 0 0 0 0 0\n");
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].interfaceName, QStringLiteral("enp4s0"));
        QCOMPARE(list[0].rxBytes, quint64(12345));
        QCOMPARE(list[0].txBytes, quint64(67890));
    }
};

QTEST_APPLESS_MAIN(ProcParsingTest)
#include "ProcParsingTest.moc"
