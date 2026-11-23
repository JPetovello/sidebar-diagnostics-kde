#include "AppearanceValues.h"

#include <QtTest>

class AppearanceValuesTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void opacityBounds()
    {
        QCOMPARE(AppearanceValues::clampOpacity(-20), 0);
        QCOMPARE(AppearanceValues::clampOpacity(0), 0);
        QCOMPARE(AppearanceValues::clampOpacity(75), 75);
        QCOMPARE(AppearanceValues::clampOpacity(100), 100);
        QCOMPARE(AppearanceValues::clampOpacity(180), 100);
    }
    void iconSizeBounds()
    {
        QCOMPARE(AppearanceValues::clampIconSize(-1), 12);
        QCOMPARE(AppearanceValues::clampIconSize(12), 12);
        QCOMPARE(AppearanceValues::clampIconSize(20), 20);
        QCOMPARE(AppearanceValues::clampIconSize(36), 36);
        QCOMPARE(AppearanceValues::clampIconSize(99), 36);
    }
    void validModes()
    {
        QVERIFY(AppearanceValues::isModeValid(QStringLiteral("solid")));
        QVERIFY(AppearanceValues::isModeValid(QStringLiteral("translucent")));
        QVERIFY(AppearanceValues::isModeValid(QStringLiteral("floating")));
        QVERIFY(!AppearanceValues::isModeValid(QStringLiteral("unknown")));
    }
};
QTEST_GUILESS_MAIN(AppearanceValuesTest)
#include "AppearanceValuesTest.moc"
