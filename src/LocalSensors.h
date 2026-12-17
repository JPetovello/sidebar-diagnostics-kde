#pragma once

#include "ProcParsing.h"
#include "CpuTopology.h"
#include "DriveProbe.h"

#include <QAbstractListModel>
#include <QElapsedTimer>
#include <QHash>
#include <QStringList>
#include <QSet>
#include <QTimer>
#include <QVariant>
#include <QVariantList>
#include <QVector>
#include <functional>
#include <optional>
#include <memory>
#include <vector>

class LocalSensors final : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString gpuModelName READ gpuModelName NOTIFY hardwareNamesChanged)
    Q_PROPERTY(QString gpuHardwareId READ gpuHardwareId NOTIFY hardwareNamesChanged)
    Q_PROPERTY(QString cpuHardwareId READ cpuHardwareId CONSTANT)
    Q_PROPERTY(QVariantList driveVolumes READ driveVolumes NOTIFY drivesChanged)
    Q_PROPERTY(QString cpuVendor READ cpuVendor CONSTANT)
    Q_PROPERTY(QString cpuModelName READ cpuModelName CONSTANT)
    Q_PROPERTY(QString cpuArchitecture READ cpuArchitecture CONSTANT)
    Q_PROPERTY(int cpuPhysicalCores READ cpuPhysicalCores CONSTANT)
    Q_PROPERTY(int cpuLogicalProcessors READ cpuLogicalProcessors CONSTANT)
    Q_PROPERTY(int cpuPackages READ cpuPackages CONSTANT)
    Q_PROPERTY(QString cpuThreadsPerCore READ cpuThreadsPerCore CONSTANT)
    Q_PROPERTY(QStringList cpuLogicalProcessorIds READ cpuLogicalProcessorIds CONSTANT)

public:
    enum Roles {
        CategoryRole = Qt::UserRole + 1,
        LabelRole,
        DisplayRole,
        AvailableRole,
        HistoryRole,
        HistoryTimeRole,
        SensorIdRole,
        DriveMountRole,
        DriveLabelRole,
        CurrentValueRole
    };

    explicit LocalSensors(QObject *parent = nullptr);
    QStringList networkAdapters() const { return m_networkAdapters; }
    QVariantList driveVolumes() const { return m_driveVolumes; }
    QStringList driveMounts() const { return m_driveMounts; }
    QString cpuModelName() const { return m_cpuModelName; }
    QString cpuVendor() const { return m_cpuTopology.vendor; }
    QString cpuArchitecture() const { return m_cpuTopology.architecture; }
    int cpuPhysicalCores() const { return m_cpuTopology.physicalCores; }
    int cpuLogicalProcessors() const { return m_cpuTopology.logicalProcessors; }
    int cpuPackages() const { return m_cpuTopology.packages; }
    QString cpuThreadsPerCore() const { return m_cpuTopology.threadsDescription(); }
    QStringList cpuLogicalProcessorIds() const { return m_cpuTopology.logicalProcessorIds; }
    QString gpuModelName() const { return m_gpuModelName; }
    QString gpuHardwareId() const { return m_gpuHardwareId; }
    QString cpuHardwareId() const {
        // CPU type/model identity is system-discovered; avoid a hard-coded SKU.
        if (m_cpuTopology.vendor.isEmpty() || m_cpuTopology.model.isEmpty()) return {};
        return m_cpuTopology.vendor + QLatin1Char('|') + m_cpuTopology.model
               + QLatin1Char('|') + m_cpuTopology.architecture;
    }
    QSet<QString> physicalNetworkAdapters() const { return m_physicalNetworkAdapters; }
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

Q_SIGNALS:
    void networkAdaptersChanged();
    void drivesChanged();
    void hardwareNamesChanged();

private:
    struct Item {
        QString id;
        QString category;
        QString label;
        QString display = QStringLiteral("Unavailable");
        bool available = false;
        QVariant currentValue; // The last numeric reading only; no copied history in QML rows.
        QVariantList history;
        QVariantList historyTimes; // Monotonic ms, paired with each history sample.
        QString driveMount;
        QString driveLabel;
    };

    friend class SensorStateTest;
    friend class DriveProbeTest;
    struct DriveIdentity {
        explicit DriveIdentity(const DriveStorage::Reading &reading);
        bool matches(const DriveStorage::Reading &reading) const;
        QString mount, mountId, block, filesystem;
    };
    void sample();
    void sampleCpuCounters(const QByteArray &procStat);
    void sampleMemory(const QByteArray &meminfo);
    void sampleNetwork(const QList<ProcParsing::NetworkCounters> &adapters,
                       const QHash<QString, QString> &ipv4,
                       const QHash<QString, int> &interfaceIds, qint64 now);
    void sampleVolumeIo(const QString &mount, const QString &prefix,
                        const QString &fullName, const QString &dev,
                        const ProcParsing::DiskCounters &current, qint64 now);
    void put(const QString &id, const QString &category, const QString &label,
             const QString &display, bool available, std::optional<double> raw = std::nullopt,
             const QString &driveMount = {}, const QString &driveLabel = {});
    void invalidateMissingReadings();
    void resetGpuHistory();
    void sampleGpu(const QString &drmRoot = QStringLiteral("/sys/class/drm"));
    void sampleCpuTemperature();
    void sampleDrives(qint64 now);
    void sampleDriveCapacity(qint64 now);
    void applyDriveReply(const DriveIdentity &identity, const QByteArray &reply,
                         const std::optional<DriveStorage::Snapshot> &live);
    void refreshDriveInventory(DriveStorage::Snapshot live);
    void invalidateDriveCapacity(DriveStorage::Reading &reading);
    void resetDriveBaseline(const QString &mount);
    void removeSensorRow(int row);
    void pruneMissingNetworkSensors(const QStringList &activeAdapters);
    void pruneMissingVolumeSensors(const QStringList &activeMounts);

    QVector<Item> m_items;
    QSet<QString> m_sampledIds;
    QString m_gpuIdentity;
    QString m_cpuFanPath;
    qint64 m_nextCpuFanSearch = 0;
    QHash<QString, int> m_ids;
    QTimer m_timer;
    QElapsedTimer m_clock;
    ProcParsing::CpuTotals m_previousCpu;
    QHash<int, ProcParsing::CpuTotals> m_previousCores;
    struct DriveJob {
        DriveIdentity identity;
        std::unique_ptr<DriveProbe> probe;
    };
    bool canStartDriveProbe(const DriveStorage::Reading &reading) const;
    std::vector<DriveJob> m_driveJobs;
    DriveStorage::Snapshot m_driveReadings;
    std::function<std::optional<DriveStorage::Snapshot>()> m_readDriveInventory = DriveStorage::mountInventory;
    QHash<QString, qint64> m_driveNextProbe;
    QHash<QString, qint64> m_driveLastSuccess;
    QSet<QString> m_driveCapacityDirty;
    QHash<QString, ProcParsing::NetworkCounters> m_previousNetwork;
    QHash<QString, int> m_previousInterfaceIds;
    qint64 m_previousNetTime = -1;
    QVariantList m_driveVolumes;
    QStringList m_driveMounts;
    QHash<QString, ProcParsing::DiskCounters> m_previousVolumeIo;
    QHash<QString, qint64> m_previousVolumeIoTime;
    QHash<QString, QString> m_previousVolumeDevice;
    QStringList m_networkAdapters;
    QSet<QString> m_physicalNetworkAdapters;
    CpuTopology m_cpuTopology;
    QString m_cpuModelName;
    QString m_gpuModelName;
    QString m_gpuHardwareId;
};
