#include "MonitoringPreferences.h"
#include "SettingsPaths.h"

#include <QCryptographicHash>

namespace {
QString localSettingsPath()
{
    return SettingsPaths::filePath(QStringLiteral("monitoring.ini"));
}

bool isKnownCategory(const QString &s)
{
    return s == QLatin1String("CPU") || s == QLatin1String("RAM")
        || s == QLatin1String("GPU") || s == QLatin1String("Disk")
        || s == QLatin1String("Network") || s == QLatin1String("Temperatures");
}

bool validMount(const QString &mount)
{
    return mount.startsWith(QLatin1Char('/')) && mount.size() <= 4096
        && !mount.contains(QLatin1Char('\0'));
}

bool canOverrideName(const QString &kind, const QString &hardwareId)
{
    return (kind == QLatin1String("CPU") || kind == QLatin1String("GPU"))
           && !hardwareId.isEmpty() && hardwareId.size() <= 2048;
}

QString displayNameKey(const QString &kind, const QString &hardwareId)
{
    // Hash the system-reported identity; don't write PCI identifiers or model
    // names into a QSettings key where special characters would be ambiguous.
    const QByteArray digest = QCryptographicHash::hash(
        (kind + QLatin1Char('|') + hardwareId).toUtf8(), QCryptographicHash::Sha256).toHex();
    return QStringLiteral("hardware/names/") + QString::fromLatin1(digest);
}

bool knownDriveMetric(const QString &metric)
{
    return metric == QLatin1String("usage") || metric == QLatin1String("used")
        || metric == QLatin1String("available") || metric == QLatin1String("read")
        || metric == QLatin1String("write");
}

QString volumeSensorId(const QString &mount, const QString &metric)
{
    if (mount == QLatin1String("/")) {
        if (metric == QLatin1String("usage")) return QStringLiteral("disk.root");
        return QStringLiteral("disk.") + metric;
    }
    const QByteArray key = mount.toUtf8().toBase64(QByteArray::Base64UrlEncoding
                                                   | QByteArray::OmitTrailingEquals);
    return QStringLiteral("disk.volume.") + QString::fromLatin1(key)
           + QLatin1Char('.') + metric;
}

bool isValidInterface(const QString &name)
{
    if (name.isEmpty() || name.size() > 128 || name.contains(QLatin1Char('/')))
        return false;
    return !name.contains(QLatin1Char('\0'));
}

bool isKnownNetMetric(const QString &metric)
{
    return metric == QLatin1String("rx") || metric == QLatin1String("tx")
        || metric == QLatin1String("ipv4");
}
} // namespace

MonitoringPreferences::MonitoringPreferences(const QString &settingsPath, QObject *parent)
    : QObject(parent),
      m_settings(settingsPath.isEmpty() ? localSettingsPath() : settingsPath,
                 QSettings::IniFormat)
{
    // One-time migration: an explicitly disabled legacy shared temperature
    // setting should not silently turn both temperatures back on.
    if (m_settings.contains(QStringLiteral("categories/Temperatures"))) {
        const bool legacy = m_settings.value(QStringLiteral("categories/Temperatures")).toBool();
        for (const QString &id : {QStringLiteral("cpu.temperature"), QStringLiteral("gpu.temperature")}) {
            const QString key = metricKey(id);
            if (!m_settings.contains(key)) m_settings.setValue(key, legacy);
        }
        m_settings.remove(QStringLiteral("categories/Temperatures"));
        syncSettings();
    }
}

QString MonitoringPreferences::customHardwareName(const QString &kind,
                                                 const QString &hardwareId) const
{
    if (!canOverrideName(kind, hardwareId)) return {};
    return m_settings.value(displayNameKey(kind, hardwareId)).toString();
}

QString MonitoringPreferences::hardwareDisplayName(const QString &kind,
                                                    const QString &hardwareId,
                                                    const QString &detectedName) const
{
    const QString custom = customHardwareName(kind, hardwareId);
    return custom.isEmpty() ? detectedName : custom;
}

void MonitoringPreferences::setCustomHardwareName(const QString &kind,
                                                   const QString &hardwareId,
                                                   const QString &name)
{
    if (!canOverrideName(kind, hardwareId)) return;
    const QString clean = name.trimmed();
    if (clean.size() > 96) return;
    for (const QChar ch : clean) {
        if (ch.category() == QChar::Other_Control) return;
    }
    const QString key = displayNameKey(kind, hardwareId);
    if (clean == customHardwareName(kind, hardwareId)) return;
    if (clean.isEmpty()) m_settings.remove(key);
    else m_settings.setValue(key, clean);
    syncSettings();
    ++m_revision;
    Q_EMIT changed();
}

QString MonitoringPreferences::adapterKey(const QString &name)
{
    const QByteArray encoded = name.toUtf8().toBase64(QByteArray::Base64UrlEncoding
                                                     | QByteArray::OmitTrailingEquals);
    return QStringLiteral("network/adapters/") + QString::fromLatin1(encoded);
}

QString MonitoringPreferences::driveKey(const QString &mount)
{
    const QByteArray encoded = mount.toUtf8().toBase64(QByteArray::Base64UrlEncoding
                                                     | QByteArray::OmitTrailingEquals);
    return QStringLiteral("drives/mounts/") + QString::fromLatin1(encoded);
}

QString MonitoringPreferences::metricKey(const QString &id)
{
    const QByteArray encoded = id.toUtf8().toBase64(QByteArray::Base64UrlEncoding
                                                   | QByteArray::OmitTrailingEquals);
    return QStringLiteral("metrics/") + QString::fromLatin1(encoded);
}

void MonitoringPreferences::persistBool(const QString &key, bool value)
{
    m_settings.setValue(key, value);
    syncSettings();
    ++m_revision;
    Q_EMIT changed();
}

bool MonitoringPreferences::categoryEnabled(const QString &category) const
{
    if (!isKnownCategory(category)) return false;
    return m_settings.value(QStringLiteral("categories/") + category, true).toBool();
}

void MonitoringPreferences::setCategoryEnabled(const QString &category, bool enabled)
{
    if (!isKnownCategory(category) || enabled == categoryEnabled(category)) return;
    persistBool(QStringLiteral("categories/") + category, enabled);
}

bool MonitoringPreferences::metricEnabled(const QString &sensorId) const
{
    if (sensorId.isEmpty()) return false;
    return m_settings.value(metricKey(sensorId),
                            !sensorId.startsWith(QLatin1String("cpu.core."))).toBool();
}

void MonitoringPreferences::setMetricEnabled(const QString &sensorId, bool enabled)
{
    if (sensorId.isEmpty() || enabled == metricEnabled(sensorId)) return;
    persistBool(metricKey(sensorId), enabled);
}

void MonitoringPreferences::setCpuCoreMetricsEnabled(const QStringList &logicalProcessorIds, bool enabled)
{
    bool changedAny = false;
    for (const QString &id : logicalProcessorIds) {
        bool ok = false;
        const int cpu = id.toInt(&ok);
        if (!ok || cpu < 0 || cpu > 65535) continue;
        const QString sensorId = QStringLiteral("cpu.core.") + QString::number(cpu);
        if (metricEnabled(sensorId) == enabled) continue;
        m_settings.setValue(metricKey(sensorId), enabled);
        changedAny = true;
    }
    if (changedAny) {
        syncSettings();
        ++m_revision;
        Q_EMIT changed();
    }
}

bool MonitoringPreferences::driveEnabled(const QString &mount) const
{
    if (!validMount(mount)) return false;
    return m_settings.value(driveKey(mount) + QStringLiteral("/enabled"),
                            mount == QLatin1String("/")).toBool();
}

void MonitoringPreferences::setDriveEnabled(const QString &mount, bool enabled)
{
    if (!validMount(mount) || !m_driveMounts.contains(mount)
        || enabled == driveEnabled(mount)) return;
    persistBool(driveKey(mount) + QStringLiteral("/enabled"), enabled);
}

bool MonitoringPreferences::driveMetricEnabled(const QString &mount, const QString &metric) const
{
    if (!validMount(mount) || !knownDriveMetric(metric)) return false;
    // Keep the original root-metric preferences compatible with older versions.
    return m_settings.value(metricKey(volumeSensorId(mount, metric)), true).toBool();
}

void MonitoringPreferences::setDriveMetricEnabled(const QString &mount, const QString &metric, bool enabled)
{
    if (!validMount(mount) || !m_driveMounts.contains(mount)
        || !knownDriveMetric(metric) || enabled == driveMetricEnabled(mount, metric)) return;
    persistBool(metricKey(volumeSensorId(mount, metric)), enabled);
}

void MonitoringPreferences::setDiscoveredDrives(const QStringList &mounts)
{
    QStringList safe;
    for (const QString &mount : mounts) {
        if (validMount(mount) && !safe.contains(mount)) safe.append(mount);
    }
    // Keep root first, otherwise stable case-insensitive mount-path ordering.
    safe.sort(Qt::CaseInsensitive);
    if (safe.removeAll(QStringLiteral("/")) > 0) safe.prepend(QStringLiteral("/"));
    if (safe == m_driveMounts) return;
    m_driveMounts = safe;
    Q_EMIT drivesChanged();
    ++m_revision;
    Q_EMIT changed();
}

bool MonitoringPreferences::networkAdapterEnabled(const QString &name) const
{
    if (!isValidInterface(name)) return false;
    return m_settings.value(adapterKey(name) + QStringLiteral("/enabled"),
                            m_physicalAdapters.contains(name)).toBool();
}

void MonitoringPreferences::setNetworkAdapterEnabled(const QString &name, bool enabled)
{
    if (!isValidInterface(name) || !m_adapters.contains(name)
        || enabled == networkAdapterEnabled(name)) return;
    persistBool(adapterKey(name) + QStringLiteral("/enabled"), enabled);
}

bool MonitoringPreferences::networkMetricEnabled(const QString &name, const QString &metric) const
{
    if (!isValidInterface(name) || !isKnownNetMetric(metric)) return false;
    return m_settings.value(adapterKey(name) + QStringLiteral("/") + metric, true).toBool();
}

void MonitoringPreferences::setNetworkMetricEnabled(const QString &name,
                                                      const QString &metric, bool enabled)
{
    if (!isValidInterface(name) || !m_adapters.contains(name)
        || !isKnownNetMetric(metric) || enabled == networkMetricEnabled(name, metric)) return;
    persistBool(adapterKey(name) + QStringLiteral("/") + metric, enabled);
}

bool MonitoringPreferences::networkAdapterIsPhysical(const QString &name) const
{
    return m_physicalAdapters.contains(name);
}

bool MonitoringPreferences::publicIpVisible() const
{
    // Privacy-by-default for a fresh installation; existing explicit settings
    // remain authoritative. --no-public-ip always overrides this preference.
    return m_settings.value(QStringLiteral("network/publicIpv4"), false).toBool();
}

void MonitoringPreferences::setPublicIpVisible(bool enabled)
{
    if (enabled == publicIpVisible()) return;
    persistBool(QStringLiteral("network/publicIpv4"), enabled);
}

void MonitoringPreferences::setDiscoveredAdapters(const QStringList &adapters,
                                                   const QSet<QString> &physicalAdapters)
{
    QStringList safe;
    for (const QString &name : adapters) {
        if (isValidInterface(name) && !safe.contains(name)) safe.append(name);
    }
    safe.sort(Qt::CaseInsensitive);
    QSet<QString> keepPhysical;
    for (const QString &name : safe) {
        if (physicalAdapters.contains(name)) keepPhysical.insert(name);
    }
    if (safe == m_adapters && keepPhysical == m_physicalAdapters) return;
    m_adapters = safe;
    m_physicalAdapters = keepPhysical;
    Q_EMIT networkAdaptersChanged();
    ++m_revision;
    Q_EMIT changed();
}

bool MonitoringPreferences::shouldShow(const QString &sensorId, const QString &category) const
{
    if (sensorId.startsWith(QLatin1String("disk."))) {
        if (!categoryEnabled(QStringLiteral("Disk"))) return false;
        if (sensorId.startsWith(QLatin1String("disk.volume."))) {
            const QString remainder = sensorId.mid(12);
            const qsizetype dot = remainder.lastIndexOf(QLatin1Char('.'));
            if (dot <= 0) return false;
            const QString encoded = remainder.left(dot);
            const QByteArray mountBytes = QByteArray::fromBase64(encoded.toLatin1(),
                                                                  QByteArray::Base64UrlEncoding);
            const QString mount = QString::fromUtf8(mountBytes);
            const QString metric = remainder.mid(dot + 1);
            return m_driveMounts.contains(mount) && driveEnabled(mount)
                   && driveMetricEnabled(mount, metric);
        }
        // Legacy root sensor IDs remain stable for saved preferences.
        return m_driveMounts.contains(QStringLiteral("/")) && driveEnabled(QStringLiteral("/"))
               && metricEnabled(sensorId);
    }
    const bool isNetwork = sensorId.startsWith(QLatin1String("network."));
    const QString group = isNetwork ? QStringLiteral("Network") : category;
    if (!categoryEnabled(group)) return false;
    if (!isNetwork) return metricEnabled(sensorId);

    const QString remaining = sensorId.mid(8); // after "network."
    const qsizetype separator = remaining.lastIndexOf(QLatin1Char('.'));
    if (separator < 1) return false;
    const QString device = remaining.left(separator);
    const QString kind = remaining.mid(separator + 1);
    return m_adapters.contains(device) && networkAdapterEnabled(device)
           && networkMetricEnabled(device, kind);
}

// QSettings::status reports the first error encountered in this session.
bool MonitoringPreferences::settingsError() const
{
    return m_settings.status() != QSettings::NoError;
}

void MonitoringPreferences::syncSettings()
{
    m_settings.sync();
    Q_EMIT settingsErrorChanged();
}
