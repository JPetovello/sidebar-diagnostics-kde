#include <QFile>
#include "MonitoringPreferences.h"

#include <QTemporaryDir>
#include <QtTest>

class MonitoringPreferencesTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void saveFailureIsReported() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        const QString blocked = temp.filePath("blocked");
        QFile file(blocked); QVERIFY(file.open(QIODevice::WriteOnly)); file.close();
        MonitoringPreferences prefs(blocked + "/settings.ini");
        prefs.setPublicIpVisible(true);
        QVERIFY(prefs.settingsError());
    }

    void physicalAndVirtualDefaults();
    void publicIpRequiresExplicitOptIn();
    void persistedChoicesAndPerDeviceMetrics();
    void coreLoadsDefaultOff();
    void localIpv4CanBeToggled();
    void toggleDiscoveredLogicalProcessorsAsOneChange();
    void sectionVisibility();
    void driveSelectionsPersistIndependently();
    void temperatureSelectionsAreIndependent();
    void legacyTemperatureChoiceMigrates();
    void hardwareDisplayNameOverrideIsSafeAndPersistent();
};

void MonitoringPreferencesTest::publicIpRequiresExplicitOptIn()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath("privacy.ini");
    {
        MonitoringPreferences prefs(file);
        QVERIFY(!prefs.publicIpVisible()); // fresh install makes no request
        prefs.setPublicIpVisible(true);
        QVERIFY(prefs.publicIpVisible());
    }
    MonitoringPreferences loaded(file);
    QVERIFY(loaded.publicIpVisible()); // intentional choice survives restart
    loaded.setPublicIpVisible(false);
    QVERIFY(!loaded.publicIpVisible());
}

void MonitoringPreferencesTest::physicalAndVirtualDefaults()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences p(dir.filePath("monitoring.ini"));
    p.setDiscoveredAdapters({"enp6s0", "docker0", "tailscale0"}, {"enp6s0"});
    QVERIFY(p.networkAdapterEnabled("enp6s0"));
    QVERIFY(!p.networkAdapterEnabled("docker0"));
    QVERIFY(!p.networkAdapterEnabled("tailscale0"));
    QVERIFY(p.shouldShow("network.enp6s0.rx", "Network · enp6s0"));
    QVERIFY(!p.shouldShow("network.docker0.rx", "Network · docker0"));
}

void MonitoringPreferencesTest::persistedChoicesAndPerDeviceMetrics()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath("monitoring.ini");
    {
        MonitoringPreferences p(file);
        p.setDiscoveredAdapters({"enp6s0", "docker0"}, {"enp6s0"});
        p.setNetworkAdapterEnabled("docker0", true);
        p.setNetworkMetricEnabled("enp6s0", "tx", false);
        p.setMetricEnabled("cpu.load", false);
        p.setPublicIpVisible(false);
        QVERIFY(p.shouldShow("network.docker0.rx", "Network · docker0"));
        QVERIFY(!p.shouldShow("network.enp6s0.tx", "Network · enp6s0"));
        QVERIFY(!p.shouldShow("cpu.load", "CPU"));
    }
    MonitoringPreferences loaded(file);
    loaded.setDiscoveredAdapters({"enp6s0", "docker0"}, {"enp6s0"});
    QVERIFY(loaded.networkAdapterEnabled("docker0"));
    QVERIFY(!loaded.networkMetricEnabled("enp6s0", "tx"));
    QVERIFY(!loaded.metricEnabled("cpu.load"));
    QVERIFY(!loaded.publicIpVisible());
}

void MonitoringPreferencesTest::sectionVisibility()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences p(dir.filePath("monitoring.ini"));
    p.setDiscoveredAdapters({"enp6s0"}, {"enp6s0"});
    p.setCategoryEnabled("Network", false);
    QVERIFY(!p.shouldShow("network.enp6s0.rx", "Network · enp6s0"));
    QVERIFY(p.shouldShow("memory.load", "RAM"));
    p.setMetricEnabled("gpu.temperature", false);
    QVERIFY(!p.shouldShow("gpu.temperature", "GPU"));
    QVERIFY(p.shouldShow("cpu.temperature", "CPU"));
    QVERIFY(!p.shouldShow("network.fake.rx", "Network · fake"));
}

void MonitoringPreferencesTest::coreLoadsDefaultOff()
{
    QTemporaryDir dir;
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    QVERIFY(!prefs.metricEnabled("cpu.core.0"));
    QVERIFY(prefs.metricEnabled("cpu.load"));
    prefs.setMetricEnabled("cpu.core.0", true);
    QVERIFY(prefs.metricEnabled("cpu.core.0"));
}
void MonitoringPreferencesTest::localIpv4CanBeToggled()
{
    QTemporaryDir dir;
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setDiscoveredAdapters({"enp6s0"}, {"enp6s0"});
    QVERIFY(prefs.networkMetricEnabled("enp6s0", "ipv4"));
    QVERIFY(prefs.shouldShow("network.enp6s0.ipv4", "Network · enp6s0"));
    prefs.setNetworkMetricEnabled("enp6s0", "ipv4", false);
    QVERIFY(!prefs.shouldShow("network.enp6s0.ipv4", "Network · enp6s0"));
}


void MonitoringPreferencesTest::toggleDiscoveredLogicalProcessorsAsOneChange()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences p(dir.filePath("monitoring.ini"));
    QCOMPARE(p.revision(), 0);
    p.setCpuCoreMetricsEnabled({"0", "3", "12", "invalid", "-1"}, true);
    QCOMPARE(p.revision(), 1);
    QVERIFY(p.metricEnabled("cpu.core.0"));
    QVERIFY(p.metricEnabled("cpu.core.3"));
    QVERIFY(p.metricEnabled("cpu.core.12"));
    QVERIFY(!p.metricEnabled("cpu.core.-1"));
    p.setCpuCoreMetricsEnabled({"0", "3", "12"}, true);
    QCOMPARE(p.revision(), 1);
    p.setCpuCoreMetricsEnabled({"0", "3", "12"}, false);
    QCOMPARE(p.revision(), 2);
    QVERIFY(!p.metricEnabled("cpu.core.0"));
}

void MonitoringPreferencesTest::driveSelectionsPersistIndependently()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString ini = dir.filePath("monitoring.ini");
    const QString home = QStringLiteral("/mnt/linux_backup");
    const QString second = QStringLiteral("/media/USB Drive");
    const QString homeEncoded = QString::fromLatin1(
        home.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    const QString sensor = QStringLiteral("disk.volume.") + homeEncoded + QStringLiteral(".usage");
    {
        MonitoringPreferences prefs(ini);
        prefs.setDiscoveredDrives({second, home, QStringLiteral("/")});
        QCOMPARE(prefs.driveMounts().first(), QStringLiteral("/"));
        QVERIFY(prefs.driveEnabled("/"));
        QVERIFY(!prefs.driveEnabled(home));
        QVERIFY(!prefs.driveEnabled(second));
        QVERIFY(prefs.shouldShow("disk.root", "Disk"));
        QVERIFY(!prefs.shouldShow(sensor, "Disk"));
        prefs.setDriveEnabled(home, true);
        QVERIFY(prefs.shouldShow(sensor, "Disk"));
        prefs.setDriveMetricEnabled(home, "usage", false);
        QVERIFY(!prefs.shouldShow(sensor, "Disk"));
        QVERIFY(prefs.shouldShow("disk.root", "Disk"));
        prefs.setDriveMetricEnabled(home, "usage", true);
        prefs.setDriveEnabled("/", false);
        QVERIFY(!prefs.shouldShow("disk.root", "Disk"));
        QVERIFY(prefs.shouldShow(sensor, "Disk"));
    }
    MonitoringPreferences loaded(ini);
    loaded.setDiscoveredDrives({QStringLiteral("/"), home, second});
    QVERIFY(!loaded.driveEnabled("/"));
    QVERIFY(loaded.driveEnabled(home));
    QVERIFY(!loaded.driveEnabled(second));
    QVERIFY(loaded.shouldShow(sensor, "Disk"));
    loaded.setDiscoveredDrives({QStringLiteral("/")});
    QVERIFY(!loaded.shouldShow(sensor, "Disk")); // unplugged volume hidden
    loaded.setDiscoveredDrives({QStringLiteral("/"), home});
    QVERIFY(loaded.shouldShow(sensor, "Disk")); // selection survives remount
    QVERIFY(!loaded.shouldShow("disk.volume.not-a-valid.mount", "Disk"));
    QVERIFY(!loaded.shouldShow("disk.volume.no-metric", "Disk"));
    QVERIFY(!loaded.shouldShow("disk.volume..usage", "Disk"));
}

void MonitoringPreferencesTest::temperatureSelectionsAreIndependent()
{
    QTemporaryDir dir;
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    QVERIFY(prefs.shouldShow("cpu.temperature", "CPU"));
    QVERIFY(prefs.shouldShow("gpu.temperature", "GPU"));
    prefs.setMetricEnabled("gpu.temperature", false);
    QVERIFY(prefs.shouldShow("cpu.temperature", "CPU"));
    QVERIFY(!prefs.shouldShow("gpu.temperature", "GPU"));
    prefs.setMetricEnabled("gpu.temperature", true);
    prefs.setCategoryEnabled("CPU", false);
    QVERIFY(!prefs.shouldShow("cpu.temperature", "CPU"));
    QVERIFY(prefs.shouldShow("gpu.temperature", "GPU"));
}

void MonitoringPreferencesTest::legacyTemperatureChoiceMigrates()
{
    QTemporaryDir dir;
    const QString ini = dir.filePath("monitoring.ini");
    {
        QSettings settings(ini, QSettings::IniFormat);
        settings.setValue("categories/Temperatures", false);
        settings.sync();
    }
    MonitoringPreferences prefs(ini);
    QVERIFY(!prefs.shouldShow("cpu.temperature", "CPU"));
    QVERIFY(!prefs.shouldShow("gpu.temperature", "GPU"));
    prefs.setMetricEnabled("cpu.temperature", true);
    QVERIFY(prefs.shouldShow("cpu.temperature", "CPU"));
    QVERIFY(!prefs.shouldShow("gpu.temperature", "GPU"));
}

QTEST_GUILESS_MAIN(MonitoringPreferencesTest)
void MonitoringPreferencesTest::hardwareDisplayNameOverrideIsSafeAndPersistent()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath("monitoring.ini");
    const QString amdId = "pci|0000:03:00.0|0x1002|0x7550|0x1043|0x061a|0xc0";
    const QString differentGpu = "pci|0000:03:00.0|0x10de|0x30a0|0x1458|0x420a|0xa1";
    const QString detected = "Detected driver name";
    {
        MonitoringPreferences prefs(file);
        QCOMPARE(prefs.hardwareDisplayName("GPU", amdId, detected), detected);
        prefs.setCustomHardwareName("GPU", amdId, "  Personal GPU name  ");
        QCOMPARE(prefs.hardwareDisplayName("GPU", amdId, detected), "Personal GPU name");
        QCOMPARE(prefs.hardwareDisplayName("GPU", differentGpu, detected), detected);
        QCOMPARE(prefs.hardwareDisplayName("CPU", amdId, detected), detected);
        prefs.setCustomHardwareName("GPU", "", "Must not be saved");
        QVERIFY(prefs.customHardwareName("GPU", "").isEmpty());
        prefs.setCustomHardwareName("GPU", amdId, QString(97, QLatin1Char('A')));
        QCOMPARE(prefs.customHardwareName("GPU", amdId), "Personal GPU name");
        prefs.setCustomHardwareName("GPU", amdId, "Bad\nName");
        QCOMPARE(prefs.customHardwareName("GPU", amdId), "Personal GPU name");
    }
    {
        MonitoringPreferences loaded(file);
        QCOMPARE(loaded.hardwareDisplayName("GPU", amdId, detected), "Personal GPU name");
        QCOMPARE(loaded.hardwareDisplayName("GPU", differentGpu, detected), detected);
        loaded.setCustomHardwareName("GPU", amdId, "");
        QCOMPARE(loaded.hardwareDisplayName("GPU", amdId, detected), detected);
    }
    MonitoringPreferences afterReset(file);
    QCOMPARE(afterReset.hardwareDisplayName("GPU", amdId, detected), detected);
}

#include "MonitoringPreferencesTest.moc"
