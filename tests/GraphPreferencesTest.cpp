#include <QFile>
#include "GraphPreferences.h"
#include "GraphValues.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <limits>

class GraphPreferencesTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void saveFailureIsReported() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        const QString blocked = temp.filePath("blocked");
        QFile file(blocked); QVERIFY(file.open(QIODevice::WriteOnly)); file.close();
        GraphPreferences prefs(blocked + "/settings.ini");
        prefs.setGridVisible(true);
        QVERIFY(prefs.settingsError());
    }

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

    void gapsDoNotBecomeContinuousHistory()
    {
        const QVariantList values{1.0, 2.0, 3.0, 4.0, 5.0};
        const QVariantList times{0LL, 1000LL, 9000LL, 10000LL, 11200LL};
        QCOMPARE(GraphValues::windowed(values, times, 60), (QVariantList{3.0, 4.0, 5.0}));
        QCOMPARE(GraphValues::windowed(times, times, 60), (QVariantList{9000LL, 10000LL, 11200LL}));
        QCOMPARE(GraphValues::windowed(values, times, 60, 2), (QVariantList{3.0, 5.0}));
        QCOMPARE(GraphValues::windowed(times, times, 60, 2), (QVariantList{9000LL, 11200LL}));
        QCOMPARE(GraphValues::windowed({1.0, 2.0}, {0LL, 8000LL}, 60), (QVariantList{2.0}));
        QCOMPARE(GraphValues::windowed({1.0, 2.0}, {1000LL, 1000LL}, 60), (QVariantList{2.0}));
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
            QCOMPARE(prefs.visualizationModeFor(QStringLiteral("cpu")), QStringLiteral("standard"));
            QSignalSpy spy(&prefs, &GraphPreferences::changed);
            prefs.setGlobalColor(QStringLiteral("#22c55e"));
            prefs.setSectionColor(QStringLiteral("gpu"), QStringLiteral("#A855F7"));
            prefs.setSectionColor(QStringLiteral("../../bad"), QStringLiteral("#FFFFFF"));
            prefs.setSectionEnabled(QStringLiteral("cpu"), false);
            QCOMPARE(prefs.visualizationModeFor(QStringLiteral("cpu")), QStringLiteral("none"));
            prefs.setVisualizationModeFor(QStringLiteral("gpu"), QStringLiteral("line"));
            prefs.setVisualizationModeFor(QStringLiteral("cpu"), QStringLiteral("standard"));
            prefs.setVisualizationModeFor(QStringLiteral("unknown"), QStringLiteral("line"));
            prefs.setVisualizationModeFor(QStringLiteral("ram"), QStringLiteral("invalid"));
            prefs.setHistorySeconds(900);
            prefs.setLineThickness(3.2);
            prefs.setGridVisible(true);
            QCOMPARE(spy.size(), 8);
            QCOMPARE(prefs.colorFor(QStringLiteral("cpu")), QStringLiteral("#22C55E"));
            QCOMPARE(prefs.colorFor(QStringLiteral("gpu")), QStringLiteral("#A855F7"));
            QCOMPARE(prefs.lineThickness(), 3.0);
            QCOMPARE(prefs.historySeconds(), 900);
            QVERIFY(prefs.sectionEnabled(QStringLiteral("cpu")));
            QCOMPARE(prefs.visualizationModeFor(QStringLiteral("gpu")), QStringLiteral("line"));
        }
        {
            GraphPreferences prefs(path);
            QCOMPARE(prefs.globalColor(), QStringLiteral("#22C55E"));
            QCOMPARE(prefs.colorFor(QStringLiteral("gpu")), QStringLiteral("#A855F7"));
            QVERIFY(prefs.hasColorOverride(QStringLiteral("gpu")));
            QCOMPARE(prefs.historySeconds(), 900);
            QCOMPARE(prefs.lineThickness(), 3.0);
            QVERIFY(prefs.gridVisible());
            QVERIFY(prefs.sectionEnabled(QStringLiteral("cpu")));
            QCOMPARE(prefs.visualizationModeFor(QStringLiteral("gpu")), QStringLiteral("line"));
            prefs.setVisualizationModeFor(QStringLiteral("gpu"), QStringLiteral("none"));
            QCOMPARE(prefs.visualizationModeFor(QStringLiteral("gpu")), QStringLiteral("none"));
            prefs.clearSectionColor(QStringLiteral("gpu"));
            QCOMPARE(prefs.colorFor(QStringLiteral("gpu")), QStringLiteral("#22C55E"));
            prefs.restoreDefaults();
        }
        {
            GraphPreferences prefs(path);
            QCOMPARE(prefs.globalColor(), QStringLiteral("#67B7F7"));
            QVERIFY(prefs.sectionEnabled(QStringLiteral("cpu")));
            QCOMPARE(prefs.visualizationModeFor(QStringLiteral("gpu")), QStringLiteral("standard"));
            QCOMPARE(prefs.visualizationModeFor(QStringLiteral("cpu")), QStringLiteral("standard"));
            QVERIFY(!prefs.hasColorOverride(QStringLiteral("gpu")));
            QVERIFY(!prefs.gridVisible());
            QCOMPARE(prefs.historySeconds(), 60);
        }
    }
};
QTEST_GUILESS_MAIN(GraphPreferencesTest)
#include "GraphPreferencesTest.moc"
