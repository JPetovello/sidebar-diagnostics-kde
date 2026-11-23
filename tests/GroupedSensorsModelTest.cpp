#include "GroupedSensorsModel.h"
#include "LocalSensors.h"
#include "MonitoringPreferences.h"

#include <QAbstractListModel>
#include <QTemporaryDir>
#include <QtTest>

namespace {
struct Reading {
    QString id;
    QString category;
    QString label;
    QString driveMount;
    QString driveLabel;
};

class ReadingsModel final : public QAbstractListModel {
public:
    explicit ReadingsModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    void assign(const QVector<Reading> &readings) {
        beginResetModel();
        m_readings = readings;
        endResetModel();
    }
    int rowCount(const QModelIndex &parent = {}) const override {
        return parent.isValid() ? 0 : m_readings.size();
    }
    QVariant data(const QModelIndex &idx, int role) const override {
        if (!idx.isValid() || idx.row() < 0 || idx.row() >= m_readings.size()) return {};
        const auto &r = m_readings[idx.row()];
        switch (role) {
        case LocalSensors::SensorIdRole: return r.id;
        case LocalSensors::CategoryRole: return r.category;
        case LocalSensors::LabelRole: return r.label;
        case LocalSensors::DisplayRole: return QStringLiteral("22.0%");
        case LocalSensors::AvailableRole: return true;
        case LocalSensors::HistoryRole: return QVariantList{4.0, 12.0, 22.0};
        case LocalSensors::DriveMountRole: return r.driveMount;
        case LocalSensors::DriveLabelRole: return r.driveLabel;
        default: return {};
        }
    }
private:
    QVector<Reading> m_readings;
};

QVariantList readingsAt(const GroupedSensorsModel &model, int row)
{
    return model.data(model.index(row), GroupedSensorsModel::MetricsRole).toList();
}
} // namespace

class GroupedSensorsModelTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void separateSensorsShareOneCard();
    void hidingMetricsAndSectionsReflows();
    void networkAdaptersAreSubsections();
    void temperatureAndNetworkPrivacyControls();
    void cliDisablesPublicIpDisplay();
    void sensorDisappearRemovesEmptySection();
    void twoDrivesHaveIndependentSubheadings();
};

void GroupedSensorsModelTest::separateSensorsShareOneCard()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    MonitoringPreferences prefs(temp.filePath(QStringLiteral("monitoring.ini")));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredDrives({QStringLiteral("/")});
    ReadingsModel source;
    source.assign({{"cpu.load", "CPU", "Load"},
                   {"cpu.temperature", "CPU", "CPU temperature"},
                   {"cpu.clock", "CPU", "Clock speed"},
                   {"memory.load", "RAM", "Used"},
                   {"gpu.load", "GPU", "Load"},
                   {"gpu.temperature", "GPU", "GPU temperature"},
                   {"disk.root", "Disk", "Used"}});
    GroupedSensorsModel grouped(&source, &prefs);
    grouped.setHardwareNames(QStringLiteral("AMD Ryzen 9 5950X"),
                             QStringLiteral("AMD Radeon RX 9070 XT"));
    QTRY_COMPARE(grouped.rowCount(), 4);
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::GroupIdRole).toString(), QStringLiteral("cpu"));
    QCOMPARE(readingsAt(grouped, 0).size(), 3);
    QCOMPARE(readingsAt(grouped, 2).size(), 2);
    QTRY_COMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::HardwareNameRole).toString(),
                 QStringLiteral("AMD Ryzen 9 5950X"));
    QTRY_COMPARE(grouped.data(grouped.index(2), GroupedSensorsModel::HardwareNameRole).toString(),
                 QStringLiteral("AMD Radeon RX 9070 XT"));
}

void GroupedSensorsModelTest::hidingMetricsAndSectionsReflows()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    MonitoringPreferences prefs(temp.filePath(QStringLiteral("monitoring.ini")));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredDrives({QStringLiteral("/")});
    ReadingsModel source;
    source.assign({{"cpu.load", "CPU", "Load"}, {"cpu.clock", "CPU", "Clock"},
                   {"memory.load", "RAM", "Used"}, {"gpu.load", "GPU", "Load"}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 3);
    prefs.setMetricEnabled(QStringLiteral("cpu.clock"), false);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 1);
    prefs.setCategoryEnabled(QStringLiteral("RAM"), false);
    QTRY_COMPARE(grouped.rowCount(), 2);
    QCOMPARE(grouped.data(grouped.index(1), GroupedSensorsModel::GroupIdRole).toString(), QStringLiteral("gpu"));
    prefs.setCategoryEnabled(QStringLiteral("RAM"), true);
    QTRY_COMPARE(grouped.rowCount(), 3);
    prefs.setMetricEnabled(QStringLiteral("cpu.load"), false);
    QTRY_COMPARE(grouped.rowCount(), 2); // CPU has no readings: no empty card
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::GroupIdRole).toString(), QStringLiteral("ram"));
}

void GroupedSensorsModelTest::networkAdaptersAreSubsections()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    MonitoringPreferences prefs(temp.filePath(QStringLiteral("monitoring.ini")));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredAdapters({QStringLiteral("enp6s0"), QStringLiteral("docker0")},
                                {QStringLiteral("enp6s0")});
    ReadingsModel source;
    source.assign({{"network.enp6s0.rx", "Network · enp6s0", "Download"},
                   {"network.enp6s0.tx", "Network · enp6s0", "Upload"},
                   {"network.docker0.rx", "Network · docker0", "Download"},
                   {"network.docker0.tx", "Network · docker0", "Upload"}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    QCOMPARE(readingsAt(grouped, 0).size(), 2); // virtual interface hidden by default
    const auto first = readingsAt(grouped, 0).at(0).toMap();
    const auto second = readingsAt(grouped, 0).at(1).toMap();
    QCOMPARE(first.value(QStringLiteral("deviceHeader")).toString(), QStringLiteral("enp6s0"));
    QVERIFY(second.value(QStringLiteral("deviceHeader")).toString().isEmpty());
    prefs.setNetworkAdapterEnabled(QStringLiteral("docker0"), true);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 4);
    prefs.setNetworkMetricEnabled(QStringLiteral("docker0"), QStringLiteral("rx"), false);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 3);
    QCOMPARE(readingsAt(grouped, 0).at(2).toMap().value(QStringLiteral("deviceHeader")).toString(),
             QStringLiteral("docker0")); // upload-only must still display the adapter label
    prefs.setNetworkAdapterEnabled(QStringLiteral("enp6s0"), false);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 1);
}

void GroupedSensorsModelTest::temperatureAndNetworkPrivacyControls()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    MonitoringPreferences prefs(temp.filePath(QStringLiteral("monitoring.ini")));
    ReadingsModel source;
    source.assign({{"cpu.temperature", "CPU", "CPU temperature"},
                   {"gpu.temperature", "GPU", "GPU temperature"}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 3); // CPU, GPU, public IPv4-only Network
    prefs.setMetricEnabled(QStringLiteral("cpu.temperature"), false);
    QTRY_COMPARE(grouped.rowCount(), 2); // GPU + Network; CPU hidden independently
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::GroupIdRole).toString(),
             QStringLiteral("gpu"));
    prefs.setMetricEnabled(QStringLiteral("cpu.temperature"), true);
    QTRY_COMPARE(grouped.rowCount(), 3);
    prefs.setCategoryEnabled(QStringLiteral("CPU"), false);
    QTRY_COMPARE(grouped.rowCount(), 2); // GPU + Network, CPU stays hidden
    prefs.setPublicIpVisible(false);
    QTRY_COMPARE(grouped.rowCount(), 1);
}

void GroupedSensorsModelTest::cliDisablesPublicIpDisplay()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    MonitoringPreferences prefs(temp.filePath(QStringLiteral("monitoring.ini")));
    ReadingsModel source;
    source.assign({});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1); // user preference still enabled
    grouped.setPublicIpAllowed(false); // --no-public-ip overrides visibility
    QTRY_COMPARE(grouped.rowCount(), 0);
    grouped.setPublicIpAllowed(true);
    QTRY_COMPARE(grouped.rowCount(), 1);
    prefs.setPublicIpVisible(false);
    QTRY_COMPARE(grouped.rowCount(), 0);
}

void GroupedSensorsModelTest::sensorDisappearRemovesEmptySection()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    MonitoringPreferences prefs(temp.filePath(QStringLiteral("monitoring.ini")));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredDrives({QStringLiteral("/")});
    ReadingsModel source;
    source.assign({{"cpu.load", "CPU", "Load"}, {"disk.root", "Disk", "Used"}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 2);
    source.assign({{"disk.root", "Disk", "Used"}});
    QTRY_COMPARE(grouped.rowCount(), 1);
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::GroupIdRole).toString(),
             QStringLiteral("disk"));
}

void GroupedSensorsModelTest::twoDrivesHaveIndependentSubheadings()
{
    QTemporaryDir dir;
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredDrives({QStringLiteral("/"), QStringLiteral("/mnt/linux_backup")});
    prefs.setDriveEnabled(QStringLiteral("/mnt/linux_backup"), true);
    const QString volumeId = QString::fromLatin1(QStringLiteral("/mnt/linux_backup").toUtf8()
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    ReadingsModel source;
    source.assign({
        {"disk.root", "Disk", "Usage", "/", "Root filesystem (/)"},
        {"disk.used", "Disk", "Used space", "/", "Root filesystem (/)"},
        {"disk.volume." + volumeId + ".usage", "Disk", "Usage", "/mnt/linux_backup", "Linux Backup (/mnt/linux_backup)"},
        {"disk.volume." + volumeId + ".available", "Disk", "Available", "/mnt/linux_backup", "Linux Backup (/mnt/linux_backup)"}
    });
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    QCOMPARE(readingsAt(grouped, 0).size(), 4);
    QCOMPARE(readingsAt(grouped, 0).at(0).toMap().value("deviceHeader").toString(),
             QStringLiteral("Root filesystem (/)"));
    QCOMPARE(readingsAt(grouped, 0).at(1).toMap().value("deviceHeader").toString(),
             QString());
    QCOMPARE(readingsAt(grouped, 0).at(2).toMap().value("deviceHeader").toString(),
             QStringLiteral("Linux Backup (/mnt/linux_backup)"));
    prefs.setDriveEnabled("/", false);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 2);
    QCOMPARE(readingsAt(grouped, 0).at(0).toMap().value("deviceHeader").toString(),
             QStringLiteral("Linux Backup (/mnt/linux_backup)"));
    prefs.setDriveEnabled("/mnt/linux_backup", false);
    QTRY_COMPARE(grouped.rowCount(), 0);
}

QTEST_GUILESS_MAIN(GroupedSensorsModelTest)
#include "GroupedSensorsModelTest.moc"
