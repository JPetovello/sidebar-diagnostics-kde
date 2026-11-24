#pragma once

#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QSet>

// Preferences for every monitoring category. Network adapters are the first
// fully configurable hardware family; remaining categories already use the
// same persisted metric visibility interface.
class MonitoringPreferences final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool settingsError READ settingsError NOTIFY settingsErrorChanged)
    Q_PROPERTY(QStringList networkAdapters READ networkAdapters NOTIFY networkAdaptersChanged)
    Q_PROPERTY(bool publicIpVisible READ publicIpVisible WRITE setPublicIpVisible NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
public:
    bool settingsError() const;
    explicit MonitoringPreferences(const QString &settingsPath = {}, QObject *parent = nullptr);
    QStringList networkAdapters() const { return m_adapters; }
    QStringList driveMounts() const { return m_driveMounts; }
    int revision() const { return m_revision; }
    bool publicIpVisible() const;

    // A user-facing label only. Does not change hardware IDs, readings or drivers.
    // Overrides are scoped to kind + discovered hardware identity; missing IDs
    // intentionally cannot be renamed to avoid a label leaking to another device.
    Q_INVOKABLE QString customHardwareName(const QString &kind, const QString &hardwareId) const;
    Q_INVOKABLE QString hardwareDisplayName(const QString &kind, const QString &hardwareId,
                                            const QString &detectedName) const;
    Q_INVOKABLE void setCustomHardwareName(const QString &kind, const QString &hardwareId,
                                          const QString &name);
    Q_INVOKABLE bool categoryEnabled(const QString &category) const;
    Q_INVOKABLE void setCategoryEnabled(const QString &category, bool enabled);
    Q_INVOKABLE bool metricEnabled(const QString &sensorId) const;
    Q_INVOKABLE void setMetricEnabled(const QString &sensorId, bool enabled);
    Q_INVOKABLE void setCpuCoreMetricsEnabled(const QStringList &logicalProcessorIds, bool enabled);
    Q_INVOKABLE bool driveEnabled(const QString &mount) const;
    Q_INVOKABLE void setDriveEnabled(const QString &mount, bool enabled);
    Q_INVOKABLE bool driveMetricEnabled(const QString &mount, const QString &metric) const;
    Q_INVOKABLE void setDriveMetricEnabled(const QString &mount, const QString &metric, bool enabled);
    Q_INVOKABLE bool networkAdapterEnabled(const QString &name) const;
    Q_INVOKABLE void setNetworkAdapterEnabled(const QString &name, bool enabled);
    Q_INVOKABLE bool networkMetricEnabled(const QString &name, const QString &metric) const;
    Q_INVOKABLE void setNetworkMetricEnabled(const QString &name, const QString &metric, bool enabled);
    Q_INVOKABLE bool networkAdapterIsPhysical(const QString &name) const;
    Q_INVOKABLE bool shouldShow(const QString &sensorId, const QString &category) const;
    void setPublicIpVisible(bool enabled);
    void setDiscoveredAdapters(const QStringList &adapters, const QSet<QString> &physicalAdapters);
    void setDiscoveredDrives(const QStringList &mounts);
Q_SIGNALS:
    void settingsErrorChanged();
    void changed();
    void networkAdaptersChanged();
    void drivesChanged();
private:
    void syncSettings();
    static QString adapterKey(const QString &name);
    static QString driveKey(const QString &mount);
    static QString metricKey(const QString &id);
    void persistBool(const QString &key, bool value);
    QSettings m_settings;
    QStringList m_adapters;
    QStringList m_driveMounts;
    QSet<QString> m_physicalAdapters;
    int m_revision = 0;
};
