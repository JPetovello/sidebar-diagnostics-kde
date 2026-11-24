#include "UpdateChecker.h"

#include <QtTest>

class UpdateCheckerTest final : public QObject
{
    Q_OBJECT

private slots:
    void versionComparison_data()
    {
        QTest::addColumn<QString>("release");
        QTest::addColumn<QString>("installed");
        QTest::addColumn<int>("expected");
        QTest::newRow("new patch") << QStringLiteral("v0.1.1") << QStringLiteral("0.1.0") << 1;
        QTest::newRow("same") << QStringLiteral("v0.1.0") << QStringLiteral("0.1.0") << 0;
        QTest::newRow("old patch") << QStringLiteral("v0.0.36") << QStringLiteral("0.1.0") << -1;
        QTest::newRow("new minor") << QStringLiteral("0.2.0") << QStringLiteral("0.1.0") << 1;
        QTest::newRow("new major") << QStringLiteral("v1.0.0") << QStringLiteral("0.1.0") << 1;
        QTest::newRow("invalid suffix") << QStringLiteral("v0.1.0-rc1") << QStringLiteral("0.1.0") << -2;
        QTest::newRow("invalid tag") << QStringLiteral("release") << QStringLiteral("0.1.0") << -2;
        QTest::newRow("missing component") << QStringLiteral("v0.20") << QStringLiteral("0.1.0") << -2;
        QTest::newRow("invalid installed") << QStringLiteral("v0.0.22") << QStringLiteral("invalid") << -2;
        QTest::newRow("overflow") << QStringLiteral("v999999999999.0.0") << QStringLiteral("0.1.0") << -2;
    }

    void versionComparison()
    {
        QFETCH(QString, release);
        QFETCH(QString, installed);
        QFETCH(int, expected);
        QCOMPARE(UpdateChecker::compareReleaseVersions(release, installed), expected);
    }

    void noRequestOnConstruction()
    {
        UpdateChecker checker(QStringLiteral("0.1.0"));
        QVERIFY(!checker.checking());
        QVERIFY(!checker.updateAvailable());
        QVERIFY(checker.latestVersion().isEmpty());
        QVERIFY(checker.statusText().contains(QStringLiteral("Click Check")));
    }
};

QTEST_GUILESS_MAIN(UpdateCheckerTest)
#include "UpdateCheckerTest.moc"
