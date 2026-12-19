#include "GroupedSensorsModel.h"
#include "LocalSensors.h"
#include "RateUnits.h"
#include "MonitoringPreferences.h"

#include <QAbstractListModel>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QtTest>

namespace {
struct Reading {
    QString id;
    QString category;
    QString label;
    QString driveMount;
    QString driveLabel;
    bool available = true;
    QVariantList history = {4.0, 12.0, 22.0};
    QVariantList times;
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
        case LocalSensors::AvailableRole: return r.available;
        case LocalSensors::HistoryRole: return r.history;
        case LocalSensors::HistoryTimeRole: return r.times;
        case LocalSensors::CurrentValueRole: return r.available && !r.history.isEmpty()
            ? r.history.constLast() : QVariant{};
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
    void onlyChangedGroupsNotify() {
        QTemporaryDir temp; QVERIFY(temp.isValid());
        MonitoringPreferences prefs(temp.filePath("monitoring.ini"));
        ReadingsModel source;
        QVector<Reading> rows{{"cpu.load", "CPU", "Load"}, {"memory.load", "RAM", "Used"}};
        source.assign(rows);
        GroupedSensorsModel model(&source, &prefs);
        QSignalSpy spy(&model, &QAbstractItemModel::dataChanged);
        model.setHardwareNames("Test CPU", {});
        QTRY_COMPARE(spy.size(), 1);
        QCOMPARE(qvariant_cast<QModelIndex>(spy.at(0).at(0)).row(), 0);
        const auto roles = qvariant_cast<QList<int>>(spy.at(0).at(2));
        QCOMPARE(roles, QList<int>{GroupedSensorsModel::HardwareNameRole});
        spy.clear();
        source.assign(rows);
        QCoreApplication::processEvents();
        QCOMPARE(spy.size(), 0);
    }
    void separateSensorsShareOneCard();
    void hidingMetricsAndSectionsReflows();
    void networkAdaptersAreSubsections();
    void temperatureAndNetworkPrivacyControls();
    void cliDisablesPublicIpDisplay();
    void sensorDisappearRemovesEmptySection();
    void twoDrivesHaveIndependentSubheadings();
    void driveIoRemainsInItsOwnDriveSection();
    void sectionGraphUsesHistoryWithoutDuplicatingMetricPayload();
    void unavailableSensorDoesNotProvideCurrentGraph();
    void graphUsesLatestContiguousTimedHistory();
    void ipv4TextCannotProvideNumericGraph();
    void driveHistoryUsesReadRateNotCapacity();
    void graphScaleIgnoresLabelText();
    void networkHistoryPrefersDownloadAndLabelsUnits();
    void networkHasTwoSeriesAndSharedBarScale();
    void networkSeriesNeverMixAdapters();
    void networkSeriesHonoursMetricSelection();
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
    prefs.setDiscoveredAdapters({QStringLiteral("enp6s0.100"), QStringLiteral("docker0")},
                                {QStringLiteral("enp6s0.100")});
    ReadingsModel source;
    source.assign({{"network.enp6s0.100.rx", "Network · enp6s0.100", "Download"},
                   {"network.enp6s0.100.tx", "Network · enp6s0.100", "Upload"},
                   {"network.docker0.rx", "Network · docker0", "Download"},
                   {"network.docker0.tx", "Network · docker0", "Upload"}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    QCOMPARE(grouped.rowCount(grouped.index(0)), 0);
    QCOMPARE(readingsAt(grouped, 0).size(), 2); // virtual interface hidden by default
    const auto first = readingsAt(grouped, 0).at(0).toMap();
    const auto second = readingsAt(grouped, 0).at(1).toMap();
    QCOMPARE(first.value(QStringLiteral("deviceHeader")).toString(), QStringLiteral("enp6s0.100"));
    QVERIFY(second.value(QStringLiteral("deviceHeader")).toString().isEmpty());
    prefs.setNetworkAdapterEnabled(QStringLiteral("docker0"), true);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 4);
    prefs.setNetworkMetricEnabled(QStringLiteral("docker0"), QStringLiteral("rx"), false);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 3);
    QCOMPARE(readingsAt(grouped, 0).at(2).toMap().value(QStringLiteral("deviceHeader")).toString(),
             QStringLiteral("docker0")); // upload-only must still display the adapter label
    prefs.setNetworkAdapterEnabled(QStringLiteral("enp6s0.100"), false);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 1);
}

void GroupedSensorsModelTest::temperatureAndNetworkPrivacyControls()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    MonitoringPreferences prefs(temp.filePath(QStringLiteral("monitoring.ini")));
    prefs.setPublicIpVisible(true); // explicit opt-in, never default lookup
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
    prefs.setPublicIpVisible(true); // explicit opt-in for CLI override test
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

void GroupedSensorsModelTest::driveIoRemainsInItsOwnDriveSection()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath(QStringLiteral("monitoring.ini")));
    prefs.setPublicIpVisible(false);
    const QString backup = QStringLiteral("/mnt/linux_backup");
    prefs.setDiscoveredDrives({QStringLiteral("/"), backup});
    prefs.setDriveEnabled(backup, true);
    const QString volumeId = QString::fromLatin1(backup.toUtf8().toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    const QString prefix = QStringLiteral("disk.volume.") + volumeId + QLatin1Char('.');
    const QString rootLabel = QStringLiteral("Root filesystem (/)");
    const QString backupLabel = QStringLiteral("Linux Backup (/mnt/linux_backup)");

    // Reproduce the real sampler order: all capacity samples precede I/O.
    ReadingsModel source;
    source.assign({
        {"disk.root", "Disk", "Usage", "/", rootLabel},
        {"disk.used", "Disk", "Used space", "/", rootLabel},
        {"disk.available", "Disk", "Available space", "/", rootLabel},
        {prefix + "usage", "Disk", "Usage", backup, backupLabel},
        {prefix + "used", "Disk", "Used space", backup, backupLabel},
        {prefix + "available", "Disk", "Available space", backup, backupLabel},
        {"disk.read", "Disk", "Read rate", "/", rootLabel},
        {"disk.write", "Disk", "Write rate", "/", rootLabel},
        {prefix + "read", "Disk", "Read rate", backup, backupLabel},
        {prefix + "write", "Disk", "Write rate", backup, backupLabel}
    });
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    auto rows = readingsAt(grouped, 0);
    QCOMPARE(rows.size(), 10);
    const QStringList expectedIds = {
        QStringLiteral("disk.root"), QStringLiteral("disk.used"),
        QStringLiteral("disk.available"), QStringLiteral("disk.read"),
        QStringLiteral("disk.write"), prefix + QStringLiteral("usage"),
        prefix + QStringLiteral("used"), prefix + QStringLiteral("available"),
        prefix + QStringLiteral("read"), prefix + QStringLiteral("write")
    };
    for (int i = 0; i < rows.size(); ++i) {
        const auto row = rows.at(i).toMap();
        QCOMPARE(row.value(QStringLiteral("id")).toString(), expectedIds.at(i));
        QCOMPARE(row.value(QStringLiteral("device")).toString(),
                 i < 5 ? QStringLiteral("/") : backup);
        const QString expectedHeader = i == 0 ? rootLabel : i == 5 ? backupLabel : QString();
        QCOMPARE(row.value(QStringLiteral("deviceHeader")).toString(), expectedHeader);
    }

    // A metric disabled on one drive must not change the other drive's section.
    prefs.setDriveMetricEnabled(backup, QStringLiteral("read"), false);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 9);
    rows = readingsAt(grouped, 0);
    QCOMPARE(rows.at(4).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("disk.write"));
    QCOMPARE(rows.at(5).toMap().value(QStringLiteral("deviceHeader")).toString(), backupLabel);
    QCOMPARE(rows.at(8).toMap().value(QStringLiteral("id")).toString(), prefix + QStringLiteral("write"));
    prefs.setDriveEnabled(QStringLiteral("/"), false);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 4);
    QCOMPARE(readingsAt(grouped, 0).first().toMap().value(QStringLiteral("deviceHeader")).toString(),
             backupLabel);
    prefs.setDriveMetricEnabled(backup, QStringLiteral("read"), true);
    QTRY_COMPARE(readingsAt(grouped, 0).size(), 5);
    QCOMPARE(readingsAt(grouped, 0).last().toMap().value(QStringLiteral("id")).toString(),
             prefix + QStringLiteral("write"));
}

void GroupedSensorsModelTest::sectionGraphUsesHistoryWithoutDuplicatingMetricPayload()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath(QStringLiteral("monitoring.ini")));
    prefs.setPublicIpVisible(false);
    ReadingsModel source;
    source.assign({{"cpu.load", "CPU", "Load"}, {"cpu.temperature", "CPU", "Temperature"}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    const auto metrics = readingsAt(grouped, 0);
    QCOMPARE(metrics.size(), 2);
    for (const QVariant &entry : metrics)
        QVERIFY2(!entry.toMap().contains(QStringLiteral("history")),
                 "History must not be duplicated into per-metric QML payloads");
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryHistoryRole).toList(),
             (QVariantList{4.0, 12.0, 22.0}));
}

void GroupedSensorsModelTest::unavailableSensorDoesNotProvideCurrentGraph()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    ReadingsModel source;
    source.assign({{"cpu.load", "CPU", "Load", {}, {}, false, {1.0, 3.0, 7.0}},
                   {"cpu.temperature", "CPU", "Temperature", {}, {}, true, {40.0, 41.0}}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryHistoryRole).toList(),
             (QVariantList{40.0, 41.0}));
    // If every numeric source has failed, the graph must have no live trace.
    source.assign({{"cpu.load", "CPU", "Load", {}, {}, false, {1.0, 3.0, 7.0}}});
    QTRY_COMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryHistoryRole).toList(),
                 QVariantList{});
}

void GroupedSensorsModelTest::graphUsesLatestContiguousTimedHistory()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    ReadingsModel source;
    source.assign({{"cpu.load", "CPU", "Load", {}, {}, true,
                    {1.0, 2.0, 3.0, 4.0}, {0LL, 1000LL, 8000LL, 9100LL}}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryHistoryRole).toList(),
             (QVariantList{3.0, 4.0}));
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryTimesRole).toList(),
             (QVariantList{8000LL, 9100LL}));
    source.assign({{"cpu.load", "CPU", "Load", {}, {}, true, {1.0, 2.0}, {0LL, 8000LL}}});
    QTRY_COMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryHistoryRole).toList(),
                 QVariantList{});
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryTimesRole).toList(), QVariantList{});
}

void GroupedSensorsModelTest::ipv4TextCannotProvideNumericGraph()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredAdapters({QStringLiteral("enp6s0")}, {QStringLiteral("enp6s0")});
    ReadingsModel source;
    // An old sampler incorrectly recorded text IPv4 as repeated zeroes.
    source.assign({{"network.enp6s0.ipv4", "Network · enp6s0", "Local IPv4",
                    {}, {}, true, {0.0, 0.0, 0.0}}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    QCOMPARE(readingsAt(grouped, 0).size(), 1);
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryHistoryRole).toList(),
             QVariantList{});
}

void GroupedSensorsModelTest::driveHistoryUsesReadRateNotCapacity()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredDrives({QStringLiteral("/")});
    ReadingsModel source;
    source.assign({{"disk.root", "Disk", "Usage", "/", "Root filesystem (/)" ,true, {42.0, 42.0, 42.0}},
                   {"disk.read", "Disk", "Read rate", "/", "Root filesystem (/)" ,true, {0.0, 1024.0, 2048.0}}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    const auto history = grouped.data(grouped.index(0), GroupedSensorsModel::SummaryHistoryRole).toList();
    QCOMPARE(history.size(), 3);
    QCOMPARE(history.constLast().toDouble(), RateUnits::toMBPerSecond(2048.0));
    QVERIFY(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryLabelRole)
                .toString().contains(QStringLiteral("Read activity (MB/s)")));
}

void GroupedSensorsModelTest::graphScaleIgnoresLabelText()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    const QString path = QStringLiteral("/mnt/<backup> (%)");
    prefs.setDiscoveredDrives({path});
    prefs.setDriveEnabled(path, true);
    const QString volumeId = QString::fromLatin1(path.toUtf8().toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
    ReadingsModel source;
    const Reading read{"disk.volume." + volumeId + ".read", "Disk", "Read", path, path,
                       true, {1024.0, 2048.0}};
    source.assign({read});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    auto unit = [&]() { return grouped.data(grouped.index(0), GroupedSensorsModel::SummaryUnitRole).toInt(); };
    const auto label = grouped.data(grouped.index(0), GroupedSensorsModel::SummaryLabelRole).toString();
    QVERIFY(label.contains(path));
    QCOMPARE(unit(), static_cast<int>(GroupedSensorsModel::SummaryUnit::MBPerSecond));
    source.assign({{"cpu.load", "CPU", "Load"}, {"cpu.temperature", "CPU", "Temperature"}});
    QTRY_COMPARE(unit(), static_cast<int>(GroupedSensorsModel::SummaryUnit::Percent));
    prefs.setMetricEnabled(QStringLiteral("cpu.load"), false);
    QTRY_COMPARE(unit(), static_cast<int>(GroupedSensorsModel::SummaryUnit::Celsius));
}

void GroupedSensorsModelTest::networkHistoryPrefersDownloadAndLabelsUnits()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredAdapters({QStringLiteral("enp6s0")}, {QStringLiteral("enp6s0")});
    ReadingsModel source;
    source.assign({{"network.enp6s0.tx", "Network", "Upload", {}, {}, true, {2.0, 3.0}},
                   {"network.enp6s0.rx", "Network", "Download", {}, {}, true, {9.0, 10.0}}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    const auto history = grouped.data(grouped.index(0), GroupedSensorsModel::SummaryHistoryRole).toList();
    QCOMPARE(history.size(), 2);
    QCOMPARE(history.constLast().toDouble(), RateUnits::toMBPerSecond(10.0));
    QVERIFY(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryLabelRole)
                .toString().contains(QStringLiteral("Transfer activity (MB/s)")));
}

void GroupedSensorsModelTest::networkHasTwoSeriesAndSharedBarScale()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredAdapters({QStringLiteral("enp6s0")}, {QStringLiteral("enp6s0")});
    ReadingsModel source;
    source.assign({{"network.enp6s0.rx", "Network", "Download", {}, {}, true, {0.0, 10.0, 80.0}, {1000LL,2000LL,3000LL}},
                   {"network.enp6s0.tx", "Network", "Upload", {}, {}, true, {0.0, 20.0, 40.0}, {1000LL,2000LL,3000LL}}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    const auto metrics = readingsAt(grouped, 0);
    QCOMPARE(metrics.size(), 2);
    const auto rx = metrics.at(0).toMap();
    const auto tx = metrics.at(1).toMap();
    QCOMPARE(rx.value("activityScale").toDouble(), tx.value("activityScale").toDouble());
    QCOMPARE(rx.value("activityScale").toDouble(), 128.0); // >80 KiB/s with headroom
    QVERIFY(rx.value("activityScaleDisplay").toString().isEmpty());
    QVERIFY(!tx.value("activityScaleDisplay").toString().isEmpty());
    const auto series = grouped.data(grouped.index(0), GroupedSensorsModel::NetworkSeriesRole).toList();
    QCOMPARE(series.size(), 2);
    QCOMPARE(series.at(0).toMap().value("direction").toString(), QStringLiteral("Download"));
    QCOMPARE(series.at(1).toMap().value("direction").toString(), QStringLiteral("Upload"));
    QCOMPARE(series.at(0).toMap().value("times").toList(), (QVariantList{1000LL,2000LL,3000LL}));
    QCOMPARE(series.at(1).toMap().value("times").toList(), (QVariantList{1000LL,2000LL,3000LL}));
    QCOMPARE(series.at(0).toMap().value("values").toList().constLast().toDouble(), RateUnits::toMBPerSecond(80.0));
    QCOMPARE(series.at(1).toMap().value("values").toList().constLast().toDouble(), RateUnits::toMBPerSecond(40.0));
    QVERIFY(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryLabelRole).toString()
                .contains(QStringLiteral("enp6s0 · Transfer activity (MB/s)")));
}

void GroupedSensorsModelTest::networkSeriesNeverMixAdapters()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredAdapters({QStringLiteral("enp6s0"), QStringLiteral("eth1")},
                                {QStringLiteral("enp6s0"), QStringLiteral("eth1")});
    prefs.setNetworkAdapterEnabled(QStringLiteral("eth1"), true);
    ReadingsModel source;
    source.assign({{"network.enp6s0.rx", "Network", "Download", {}, {}, true, {10.0, 11.0}},
                   {"network.eth1.tx", "Network", "Upload", {}, {}, true, {20.0, 21.0}}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.rowCount(), 1);
    const auto series = grouped.data(grouped.index(0), GroupedSensorsModel::NetworkSeriesRole).toList();
    QCOMPARE(series.size(), 1);
    QCOMPARE(series.at(0).toMap().value("direction").toString(), QStringLiteral("Download"));
    QVERIFY(grouped.data(grouped.index(0), GroupedSensorsModel::SummaryLabelRole).toString()
                .startsWith(QStringLiteral("enp6s0 · ")));
}

void GroupedSensorsModelTest::networkSeriesHonoursMetricSelection()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    MonitoringPreferences prefs(dir.filePath("monitoring.ini"));
    prefs.setPublicIpVisible(false);
    prefs.setDiscoveredAdapters({QStringLiteral("enp6s0")}, {QStringLiteral("enp6s0")});
    ReadingsModel source;
    source.assign({{"network.enp6s0.rx", "Network", "Download", {}, {}, true, {10.0, 11.0}},
                   {"network.enp6s0.tx", "Network", "Upload", {}, {}, true, {20.0, 21.0}}});
    GroupedSensorsModel grouped(&source, &prefs);
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::NetworkSeriesRole).toList().size(), 2);
    prefs.setNetworkMetricEnabled(QStringLiteral("enp6s0"), QStringLiteral("rx"), false);
    QTRY_COMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::NetworkSeriesRole).toList().size(), 1);
    QCOMPARE(grouped.data(grouped.index(0), GroupedSensorsModel::NetworkSeriesRole).toList().at(0).toMap()
                 .value("direction").toString(), QStringLiteral("Upload"));
    prefs.setNetworkMetricEnabled(QStringLiteral("enp6s0"), QStringLiteral("tx"), false);
    QTRY_COMPARE(grouped.rowCount(), 0);
}

QTEST_GUILESS_MAIN(GroupedSensorsModelTest)
#include "GroupedSensorsModelTest.moc"
