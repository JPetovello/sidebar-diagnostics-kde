#include "GraphPreferences.h"
#include "GraphValues.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <limits>

class GraphPreferencesTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void validateColorsAndBounds()
    {
        QCOMPARE(GraphValues::normalizeColor(QStringLiteral(" #f59e0b ")),
                 QStringLiteral("#F59E0B"));
        QVERIFY(GraphValues::normalizeColor(QStringLiteral("#XYZ123")).isEmpty());
        QVERIFY(GraphValues::normalizeColor(QStringLiteral("#1234")).isEmpty());
        QVERIFY(GraphValues::normalizeColor(QStringLiteral("red")).isEmpty());
        QVERIFY(GraphValues::validGroup(QStringLiteral("cpu")));
        QVERIFY(GraphValues::validGroup(QStringLiteral("network")));
        QVERIFY(!GraphValues::validGroup(QStringLiteral("../config")));
        QVERIFY(!GraphValues::validGroup(QStringLiteral("unknown")));
        for (int v : {15, 30, 60, 300, 900}) QVERIFY(GraphValues::validHistory(v));
        for (int v : {-1, 0, 17, 901, 3600}) QVERIFY(!GraphValues::validHistory(v));
        QCOMPARE(GraphValues::clampWidth(-10), 1.0);
        QCOMPARE(GraphValues::clampWidth(4.26), 4.5);
        QCOMPARE(GraphValues::clampWidth(100), 5.0);
        QCOMPARE(GraphValues::clampWidth(std::numeric_limits<double>::infinity()), 1.5);
    }

    void durationAndDownsampling()
    {
        QVariantList values, times;
        for (int i = 0; i <= 900; ++i) {
            values.append(i);
            times.append(qint64(i) * 1000);
        }
        const auto fifteenSec = GraphValues::windowed(values, times, 15);
        QCOMPARE(fifteenSec.size(), 16);
        QCOMPARE(fifteenSec.constFirst().toInt(), 885);
        QCOMPARE(fifteenSec.constLast().toInt(), 900);
        const auto fifteenMin = GraphValues::windowed(values, times, 900);
        QCOMPARE(fifteenMin.size(), 240);
        QCOMPARE(fifteenMin.constFirst().toInt(), 0);
        QCOMPARE(fifteenMin.constLast().toInt(), 900);
        QCOMPARE(GraphValues::windowed(values, {}, 60).size(), 0);
        QCOMPARE(GraphValues::windowed(values, times, 31).size(), 0);
    }

    void defaultsAndPersistence()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const QString path = temp.filePath(QStringLiteral("graphs.ini"));
        {
            GraphPreferences prefs(path);
            QCOMPARE(prefs.globalColor(), QStringLiteral("#67B7F7"));
            QCOMPARE(prefs.lineThickness(), 1.5);
            QCOMPARE(prefs.historySeconds(), 60);
            QVERIFY(prefs.graphsVisible());
            QVERIFY(!prefs.gridVisible());
            QVERIFY(prefs.sectionEnabled(QStringLiteral("cpu")));
            QSignalSpy spy(&prefs, &GraphPreferences::changed);
            prefs.setGlobalColor(QStringLiteral("#22c55e"));
            prefs.setSectionColor(QStringLiteral("gpu"), QStringLiteral("#A855F7"));
            prefs.setSectionColor(QStringLiteral("../../bad"), QStringLiteral("#FFFFFF"));
            prefs.setSectionEnabled(QStringLiteral("cpu"), false);
            prefs.setHistorySeconds(900);
            prefs.setLineThickness(3.2);
            prefs.setGridVisible(true);
            QCOMPARE(spy.size(), 6);
            QCOMPARE(prefs.colorFor(QStringLiteral("cpu")), QStringLiteral("#22C55E"));
            QCOMPARE(prefs.colorFor(QStringLiteral("gpu")), QStringLiteral("#A855F7"));
            QCOMPARE(prefs.lineThickness(), 3.0);
            QCOMPARE(prefs.historySeconds(), 900);
            QVERIFY(!prefs.sectionEnabled(QStringLiteral("cpu")));
        }
        {
            GraphPreferences prefs(path);
            QCOMPARE(prefs.globalColor(), QStringLiteral("#22C55E"));
            QCOMPARE(prefs.colorFor(QStringLiteral("gpu")), QStringLiteral("#A855F7"));
            QVERIFY(prefs.hasColorOverride(QStringLiteral("gpu")));
            QCOMPARE(prefs.historySeconds(), 900);
            QCOMPARE(prefs.lineThickness(), 3.0);
            QVERIFY(prefs.gridVisible());
            QVERIFY(!prefs.sectionEnabled(QStringLiteral("cpu")));
            prefs.clearSectionColor(QStringLiteral("gpu"));
            QCOMPARE(prefs.colorFor(QStringLiteral("gpu")), QStringLiteral("#22C55E"));
            prefs.restoreDefaults();
        }
        {
            GraphPreferences prefs(path);
            QCOMPARE(prefs.globalColor(), QStringLiteral("#67B7F7"));
            QVERIFY(prefs.sectionEnabled(QStringLiteral("cpu")));
            QVERIFY(!prefs.hasColorOverride(QStringLiteral("gpu")));
            QVERIFY(!prefs.gridVisible());
            QCOMPARE(prefs.historySeconds(), 60);
        }
    }
};
QTEST_GUILESS_MAIN(GraphPreferencesTest)
#include "GraphPreferencesTest.moc"
