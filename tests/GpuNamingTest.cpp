#include "GpuNaming.h"
#include <QtTest>

class GpuNamingTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void parsesDistributionPciDatabase()
    {
        const QByteArray db = "# test database\n"
            "1002  AMD\n\t7550  Navi 48 [Radeon RX 9070/9070 XT]\n"
            "\t\t1043 1234  Board [Example GPU Ultra]\n"
            "\t\t1043 1235  Other board\n"
            "\t7551  Different device\n\t\t1043 1234  Wrong board\n"
            "8086  Intel\n\t7550  Other vendor\n";
        const auto names = GpuNaming::pciNames(db, "0x1002", "0x7550", "0x1043", "0x1234");
        QCOMPARE(names.device, QStringLiteral("Navi 48 [Radeon RX 9070/9070 XT]"));
        QCOMPARE(names.subsystem, QStringLiteral("Board [Example GPU Ultra]"));
        const auto missing = GpuNaming::pciNames(db, "1002", "7550", "1043", "ffff");
        QCOMPARE(missing.device, names.device); QVERIFY(missing.subsystem.isEmpty());
        const auto other = GpuNaming::pciNames(db, "8086", "7550", "1043", "1234");
        QCOMPARE(other.device, QStringLiteral("Other vendor")); QVERIFY(other.subsystem.isEmpty());
        QVERIFY(GpuNaming::pciNames(db, "invalid", "7550", "1043", "1234").device.isEmpty());
        QVERIFY(GpuNaming::pciNames(db, "1002", "ffff", "1043", "1234").device.isEmpty());
    }

    void prefersPreciseSubsystemWithoutHardcodedModels()
    {
        QCOMPARE(GpuNaming::friendlyName("GPU architecture", "GPU family [Model A/Model B]",
                    "Vendor board [Example GPU Ultra]", "0xabcd", "0x1234"),
                 QStringLiteral("Example GPU Ultra"));
    }
    void ambiguousPciNameIsNotInvented()
    {
        QCOMPARE(GpuNaming::friendlyName("Navi 48", "Navi 48 [Radeon RX 9070/9070 XT/9070 GRE]",
                    "", "0x1002", "0x7550"),
                 QStringLiteral("Navi 48"));
    }
    void driverNameCanIdentifyArbitraryFutureHardware()
    {
        QCOMPARE(GpuNaming::friendlyName("Example Vendor Model Z72", "Chip series 72", "",
                    "0xaaaa", "0xbbbb"),
                 QStringLiteral("Example Vendor Model Z72"));
    }
    void genericFallbackForUnknownCard()
    {
        QCOMPARE(GpuNaming::friendlyName("", "Another GPU", "", "0x1002", "0x1234"),
                 QStringLiteral("Another GPU"));
        QCOMPARE(GpuNaming::friendlyName("", "", "", "0xffff", "0xffff"),
                 QStringLiteral("Graphics processor (unidentified)"));
    }
};
QTEST_APPLESS_MAIN(GpuNamingTest)
#include "GpuNamingTest.moc"
