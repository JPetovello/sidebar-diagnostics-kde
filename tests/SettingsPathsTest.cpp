#include "SettingsPaths.h"

#include <QDir>
#include <QStandardPaths>
#include <QtTest>

class SettingsPathsTest final : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void developmentAndInstalledDirectories();
};

void SettingsPathsTest::developmentAndInstalledDirectories()
{
    const QString original = qEnvironmentVariable("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME");
    const bool wasSet = qEnvironmentVariableIsSet("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME");
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    qputenv("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME", "1");
    QCOMPARE(SettingsPaths::directory(), base); // old .runtime/config/*.ini
    qunsetenv("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME");
    QCOMPARE(SettingsPaths::directory(), QDir(base).filePath(QStringLiteral("sidebar-diagnostics-kde")));
    if (wasSet) qputenv("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME", original.toUtf8());
    else qunsetenv("SIDEBAR_DIAGNOSTICS_DEV_RUNTIME");
}

QTEST_GUILESS_MAIN(SettingsPathsTest)
#include "SettingsPathsTest.moc"
