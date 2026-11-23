#include "TypographyValues.h"
#include <QtTest/QTest>

class TypographyValuesTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void fontSizeClamped()
    {
        QCOMPARE(TypographyValues::clampFontPixelSize(-20), 8);
        QCOMPARE(TypographyValues::clampFontPixelSize(12), 12);
        QCOMPARE(TypographyValues::clampFontPixelSize(39), 26);
    }
    void colourInputValidated()
    {
        QVERIFY(TypographyValues::validOpaqueRgb(QStringLiteral("#E6EDF5")));
        QCOMPARE(TypographyValues::normalizeRgb(QStringLiteral("#FF4136")), QStringLiteral("#ff4136"));
        QVERIFY(!TypographyValues::validOpaqueRgb(QStringLiteral("transparent")));
        QVERIFY(!TypographyValues::validOpaqueRgb(QStringLiteral("#12345678")));
        QVERIFY(!TypographyValues::validOpaqueRgb(QStringLiteral("#12345")));
        QVERIFY(!TypographyValues::validOpaqueRgb(QStringLiteral("#12zz56")));
        QVERIFY(TypographyValues::normalizeRgb(QStringLiteral("bad")).isEmpty());
    }
    void alignmentValidated()
    {
        QVERIFY(TypographyValues::validAlignment(QStringLiteral("left")));
        QVERIFY(TypographyValues::validAlignment(QStringLiteral("right")));
        QVERIFY(!TypographyValues::validAlignment(QStringLiteral("bottom")));
    }
};
QTEST_GUILESS_MAIN(TypographyValuesTest)
#include "TypographyValuesTest.moc"
