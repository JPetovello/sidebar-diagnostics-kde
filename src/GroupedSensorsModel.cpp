#include "GroupedSensorsModel.h"
#include "LocalSensors.h"
#include "GraphPreferences.h"
#include "GraphValues.h"
#include "MonitoringPreferences.h"

#include <QTimer>
#include <QVariantMap>
#include <utility>

namespace {
QString groupIdFor(const QString &id)
{
    if (id.startsWith(QLatin1String("cpu."))) return QStringLiteral("cpu");
    if (id.startsWith(QLatin1String("memory."))) return QStringLiteral("ram");
    if (id.startsWith(QLatin1String("gpu."))) return QStringLiteral("gpu");
    if (id.startsWith(QLatin1String("disk."))) return QStringLiteral("disk");
    if (id.startsWith(QLatin1String("network."))) return QStringLiteral("network");
    return {};
}

QString categoryFor(const QString &id)
{
    if (id.startsWith(QLatin1String("cpu."))) return QStringLiteral("CPU");
    if (id.startsWith(QLatin1String("memory."))) return QStringLiteral("RAM");
    if (id.startsWith(QLatin1String("gpu."))) return QStringLiteral("GPU");
    if (id.startsWith(QLatin1String("disk."))) return QStringLiteral("Disk");
    if (id.startsWith(QLatin1String("network."))) return QStringLiteral("Network");
    return {};
}

QString networkDevice(const QString &id)
{
    if (!id.startsWith(QLatin1String("network."))) return {};
    const QString rest = id.mid(8);
    const int dot = rest.lastIndexOf(QLatin1Char('.'));
    return dot > 0 ? rest.left(dot) : QString{};
}
} // namespace

GroupedSensorsModel::GroupedSensorsModel(QAbstractItemModel *source,
                                         MonitoringPreferences *preferences,
                                         GraphPreferences *graphPreferences,
                                         QObject *parent)
    : QAbstractListModel(parent), m_source(source), m_preferences(preferences),
      m_graphPreferences(graphPreferences)
{
    connect(source, &QAbstractItemModel::rowsInserted, this,
            [this]() { queueRefresh(); });
    connect(source, &QAbstractItemModel::rowsRemoved, this,
            [this]() { queueRefresh(); });
    connect(source, &QAbstractItemModel::modelReset, this,
            [this]() { queueRefresh(); });
    connect(source, &QAbstractItemModel::dataChanged, this,
            [this]() { queueRefresh(); });
    connect(preferences, &MonitoringPreferences::changed, this,
            [this]() { queueRefresh(); });
    if (m_graphPreferences) {
        connect(m_graphPreferences, &GraphPreferences::changed, this,
                [this]() { queueRefresh(); });
    }
    refresh();
}

int GroupedSensorsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_groups.size();
}

QVariant GroupedSensorsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_groups.size())
        return {};
    const auto &group = m_groups.at(index.row());
    switch (role) {
    case GroupIdRole: return group.id;
    case TitleRole: return group.title;
    case HardwareNameRole: return group.hardwareName;
    case MetricsRole: return group.metrics;
    case SummaryHistoryRole: return group.summaryHistory;
    default: return {};
    }
}

QHash<int, QByteArray> GroupedSensorsModel::roleNames() const
{
    return {{GroupIdRole, "groupId"}, {TitleRole, "sectionTitle"},
            {HardwareNameRole, "hardwareName"}, {MetricsRole, "readings"},
            {SummaryHistoryRole, "summaryHistory"}};
}

void GroupedSensorsModel::setHardwareNames(const QString &cpu, const QString &gpu)
{
    if (m_cpuName == cpu && m_gpuName == gpu) return;
    m_cpuName = cpu;
    m_gpuName = gpu;
    queueRefresh();
}

void GroupedSensorsModel::setPublicIpAllowed(bool allowed)
{
    if (m_publicIpAllowed == allowed) return;
    m_publicIpAllowed = allowed;
    queueRefresh();
}

void GroupedSensorsModel::queueRefresh()
{
    // Many sensor rows change during one 1-second sample; coalesce them into
    // one UI update instead of rebuilding every QML delegate for each reading.
    if (m_refreshQueued) return;
    m_refreshQueued = true;
    QTimer::singleShot(0, this, [this]() {
        m_refreshQueued = false;
        refresh();
    });
}

QVector<GroupedSensorsModel::Group> GroupedSensorsModel::collectGroups() const
{
    QVector<Group> groups;
    const auto makeGroup = [this](const QString &id, const QString &title,
                                  const QString &hardwareName) {
        Group group;
        group.id = id;
        group.title = title;
        group.hardwareName = hardwareName;
        return group;
    };
    groups.append(makeGroup(QStringLiteral("cpu"), QStringLiteral("CPU"), m_cpuName));
    groups.append(makeGroup(QStringLiteral("ram"), QStringLiteral("RAM"), QStringLiteral("System memory")));
    groups.append(makeGroup(QStringLiteral("gpu"), QStringLiteral("GPU"), m_gpuName));
    groups.append(makeGroup(QStringLiteral("disk"), QStringLiteral("Drives"), QString{}));
    groups.append(makeGroup(QStringLiteral("network"), QStringLiteral("Network"), QString{}));

    for (int sourceRow = 0; sourceRow < m_source->rowCount(); ++sourceRow) {
        const auto idx = m_source->index(sourceRow, 0);
        const QString id = m_source->data(idx, LocalSensors::SensorIdRole).toString();
        const QString category = m_source->data(idx, LocalSensors::CategoryRole).toString();
        const QString groupId = groupIdFor(id);
        const QString owningCategory = categoryFor(id);
        if (groupId.isEmpty() || !m_preferences->categoryEnabled(owningCategory)
            || !m_preferences->shouldShow(id, category)) {
            continue;
        }

        for (auto &group : groups) {
            if (group.id != groupId) continue;
            QString device = networkDevice(id);
            QString heading = device;
            if (group.id == QLatin1String("disk")) {
                device = m_source->data(idx, LocalSensors::DriveMountRole).toString();
                heading = m_source->data(idx, LocalSensors::DriveLabelRole).toString();
                if (device.isEmpty() && id.startsWith(QLatin1String("disk."))) {
                    device = QStringLiteral("/");
                    heading = QStringLiteral("Root filesystem (/)");
                }
                if (heading.isEmpty()) heading = device;
            }
            QString deviceHeader;
            if (!device.isEmpty()) {
                bool found = false;
                for (const auto &previous : group.metrics) {
                    if (previous.toMap().value(QStringLiteral("device")).toString() == device) {
                        found = true;
                        break;
                    }
                }
                if (!found) deviceHeader = heading;
            }
            const QVariantList history = m_source->data(idx, LocalSensors::HistoryRole).toList();
            QVariantMap metric;
            metric.insert(QStringLiteral("id"), id);
            QString label = m_source->data(idx, LocalSensors::LabelRole).toString();
            if (id == QLatin1String("cpu.temperature") || id == QLatin1String("gpu.temperature"))
                label = QStringLiteral("Temperature");
            else if (id == QLatin1String("cpu.load") || id == QLatin1String("gpu.load"))
                label = QStringLiteral("Utilization");
            else if (id == QLatin1String("memory.load"))
                label = QStringLiteral("Used");
            else if (id == QLatin1String("memory.available"))
                label = QStringLiteral("Available");
            else if (id == QLatin1String("disk.root"))
                label = QStringLiteral("Usage");
            metric.insert(QStringLiteral("label"), label);
            metric.insert(QStringLiteral("display"), m_source->data(idx, LocalSensors::DisplayRole));
            metric.insert(QStringLiteral("available"), m_source->data(idx, LocalSensors::AvailableRole));
            metric.insert(QStringLiteral("history"), history);
            metric.insert(QStringLiteral("device"), device);
            metric.insert(QStringLiteral("deviceHeader"), deviceHeader);
            group.metrics.append(metric);
            group.metricIds.append(id);
            // The first numeric reading is used for this section's sparkline.
            // Use actual monotonic timestamps for the chosen history window.
            if (group.summaryHistory.isEmpty() && history.size() >= 2) {
                const QVariantList times = m_source->data(idx, LocalSensors::HistoryTimeRole).toList();
                if (m_graphPreferences && !times.isEmpty()) {
                    group.summaryHistory = GraphValues::windowed(
                        history, times, m_graphPreferences->historySeconds());
                } else {
                    // Existing model tests can supply untimed synthetic history.
                    group.summaryHistory = history;
                }
            }
            break;
        }
    }

    QVector<Group> visible;
    for (auto &group : groups) {
        // Public IPv4 is part of Network, never a permanently anchored final
        // card. It should disappear and reflow when the category is disabled.
        const bool publicIpOnly = group.id == QLatin1String("network")
            && m_preferences->categoryEnabled(QStringLiteral("Network"))
            && m_publicIpAllowed && m_preferences->publicIpVisible();
        if (!group.metrics.isEmpty() || publicIpOnly)
            visible.append(std::move(group));
    }
    return visible;
}

void GroupedSensorsModel::refresh()
{
    QVector<Group> next = collectGroups();
    bool structureChanged = next.size() != m_groups.size();
    if (!structureChanged) {
        for (int i = 0; i < next.size(); ++i) {
            if (next[i].id != m_groups[i].id || next[i].metricIds != m_groups[i].metricIds) {
                structureChanged = true;
                break;
            }
        }
    }
    if (structureChanged) {
        beginResetModel();
        m_groups = std::move(next);
        endResetModel();
    } else {
        m_groups = std::move(next);
        if (!m_groups.isEmpty())
            Q_EMIT dataChanged(index(0), index(m_groups.size() - 1));
    }
}
