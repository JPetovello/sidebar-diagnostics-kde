#include "ProcParsing.h"
#include "RateUnits.h"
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
    void combinedCpuSnapshot()
    {
        const auto s = ProcParsing::cpuSnapshot("cpu 1 2 3 4 5 6 7 8 9 10\n"
            "cpu0 1 2 3 4\ncpu8192 4 3 2 1\ncpuX 1 2 3 4\ncpu65536 1 2 3 4\n");
        QCOMPARE(s.aggregate.total, quint64(36));
        QCOMPARE(s.cores.size(), 2);
        QCOMPARE(s.cores.value(8192).idle, quint64(1));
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
        const auto mem = ProcParsing::memory(
            "MemTotal: 32768 kB\nMemFree: 512 kB\nMemAvailable: 8192 kB\n"
            "Cached: 4096 kB\nSwapTotal: 2048 kB\nSwapFree: 1024 kB\n");
        QVERIFY(mem.valid);
        QCOMPARE(mem.totalKiB, quint64(32768));
        QCOMPARE(mem.availableKiB, quint64(8192));
        QVERIFY(mem.hasCache);
        QCOMPARE(mem.cachedKiB, quint64(4096));
        QVERIFY(mem.hasSwap);
        QCOMPARE(mem.swapTotalKiB - mem.swapFreeKiB, quint64(1024));
        const auto noSwap = ProcParsing::memory("MemTotal: 32768 kB\nMemAvailable: 8192 kB\n");
        QVERIFY(noSwap.valid);
        QVERIFY(!noSwap.hasSwap);
    }
    void rateFormattingUsesRealDecimalUnits()
    {
        QCOMPARE(RateUnits::formatKiBPerSecond(0), QStringLiteral("0 B/s"));
        QCOMPARE(RateUnits::formatKiBPerSecond(12500), QStringLiteral("12.80 MB/s"));
        QCOMPARE(RateUnits::formatKiBPerSecond(10), QStringLiteral("10.2 KB/s"));
        QCOMPARE(RateUnits::toMBPerSecond(12500), 12.8);
        QCOMPARE(RateUnits::formatKiBPerSecond(-1), QStringLiteral("Unavailable"));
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
