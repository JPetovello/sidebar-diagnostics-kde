#include "GpuNaming.h"
#include <QtTest>

class GpuNamingTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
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
