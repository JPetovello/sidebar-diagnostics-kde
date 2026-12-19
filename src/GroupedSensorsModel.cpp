#include "GroupedSensorsModel.h"
#include "LocalSensors.h"
#include "GraphPreferences.h"
#include "GraphValues.h"
#include "RateUnits.h"
#include "MonitoringPreferences.h"

#include <QTimer>
#include <QVariantMap>
#include <QHash>
#include <cmath>
#include <algorithm>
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
    const qsizetype dot = rest.lastIndexOf(QLatin1Char('.'));
    return dot > 0 ? rest.left(dot) : QString{};
}

// Explicitly select a meaningful, labelled data series, rather than using
// whatever numeric value appears first (which made disk capacity look flat).
int graphRank(const QString &id, const QString &group)
{
    if (group == QLatin1String("cpu")) {
        if (id == QLatin1String("cpu.load")) return 0;
        if (id == QLatin1String("cpu.temperature")) return 1;
        if (id.startsWith(QLatin1String("cpu.core."))) return 3;
    } else if (group == QLatin1String("ram")) {
        if (id == QLatin1String("memory.load")) return 0;
    } else if (group == QLatin1String("gpu")) {
        if (id == QLatin1String("gpu.load")) return 0;
        if (id == QLatin1String("gpu.temperature")) return 1;
    } else if (group == QLatin1String("disk")) {
        if (id == QLatin1String("disk.read")) return 0;
        if (id == QLatin1String("disk.write")) return 1;
        if (id.startsWith(QLatin1String("disk.volume.")) && id.endsWith(QLatin1String(".read"))) return 2;
        if (id.startsWith(QLatin1String("disk.volume.")) && id.endsWith(QLatin1String(".write"))) return 3;
    } else if (group == QLatin1String("network")) {
        if (id.endsWith(QLatin1String(".rx"))) return 0;
        if (id.endsWith(QLatin1String(".tx"))) return 1;
    }
    return 999;
}

bool isRateGraph(const QString &id)
{
    return id.startsWith(QLatin1String("network."))
        || id == QLatin1String("disk.read") || id == QLatin1String("disk.write")
        || (id.startsWith(QLatin1String("disk.volume."))
            && (id.endsWith(QLatin1String(".read")) || id.endsWith(QLatin1String(".write"))));
}

QString graphLabel(const QString &id, const QString &group)
{
    if (isRateGraph(id)) {
        const QString direction = id.endsWith(QLatin1String(".rx")) ? QStringLiteral("Download")
            : id.endsWith(QLatin1String(".tx")) ? QStringLiteral("Upload")
            : id.endsWith(QLatin1String(".read")) ? QStringLiteral("Read")
            : QStringLiteral("Write");
        return direction + QStringLiteral(" activity (MB/s)");
    }
    if (id.endsWith(QLatin1String(".temperature")))
        return QStringLiteral("Temperature history (°C)");
    if (group == QLatin1String("cpu") && id.startsWith(QLatin1String("cpu.core.")))
        return QStringLiteral("Logical CPU history (%)");
    return QStringLiteral("Utilization history (%)");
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
    // collectGroups() produces at most one row for each of the five categories.
    return parent.isValid() ? 0 : static_cast<int>(m_groups.size());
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
    case SummaryTimesRole: return group.summaryTimes;
    case SummaryLabelRole: return group.summaryLabel;
    case SummaryUnitRole: return static_cast<int>(group.summaryUnit);
    case NetworkSeriesRole: return group.networkSeries;
    default: return {};
    }
}

QHash<int, QByteArray> GroupedSensorsModel::roleNames() const
{
    return {{GroupIdRole, "groupId"}, {TitleRole, "sectionTitle"},
            {HardwareNameRole, "hardwareName"}, {MetricsRole, "readings"},
            {SummaryHistoryRole, "summaryHistory"},
            {SummaryTimesRole, "summaryTimes"},
            {SummaryLabelRole, "summaryLabel"},
            {SummaryUnitRole, "summaryUnit"},
            {NetworkSeriesRole, "networkSeries"}};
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
    const auto makeGroup = [](const QString &id, const QString &title,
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

    // Collect bounded histories for the selected network adapter. Both rate
    // bars use one shared per-device scale; the optional line graph gets two
    // distinct time series without copying full histories into every row.
    QHash<QString, double> networkPeaks;
    QHash<QString, QVariantList> networkSeriesByDevice;
    QStringList networkDeviceOrder;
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
            metric.insert(QStringLiteral("value"), m_source->data(idx, LocalSensors::CurrentValueRole));
            metric.insert(QStringLiteral("device"), device);
            metric.insert(QStringLiteral("deviceHeader"), deviceHeader);
            group.metrics.append(metric);
            group.metricIds.append(id);
            if (group.id == QLatin1String("network")
                && (id.endsWith(QLatin1String(".rx")) || id.endsWith(QLatin1String(".tx")))) {
                if (!networkDeviceOrder.contains(device)) networkDeviceOrder.append(device);
                if (m_source->data(idx, LocalSensors::AvailableRole).toBool()) {
                    const QVariant current = m_source->data(idx, LocalSensors::CurrentValueRole);
                    double peak = current.isValid() ? std::max(0.0, current.toDouble()) : 0.0;
                    const QVariantList fullHistory = m_source->data(idx, LocalSensors::HistoryRole).toList();
                    // One-minute recent peak; bounded scan even for 24/7 operation.
                    for (int j = std::max(0, int(fullHistory.size()) - 60);
                         j < fullHistory.size(); ++j) {
                        const double sample = fullHistory.at(j).toDouble();
                        if (std::isfinite(sample)) peak = std::max(peak, sample);
                    }
                    networkPeaks[device] = std::max(networkPeaks.value(device, 0.0), peak);
                    const QVariantList times = m_source->data(idx, LocalSensors::HistoryTimeRole).toList();
                    QVariantList values;
                    QVariantList selectedTimes;
                    if (!times.isEmpty() && times.size() == fullHistory.size()) {
                        const int seconds = m_graphPreferences
                            ? m_graphPreferences->historySeconds() : 60;
                        values = GraphValues::windowed(fullHistory, times, seconds);
                        selectedTimes = GraphValues::windowed(times, times, seconds);
                    } else {
                        const int first = std::max(0, int(fullHistory.size()) - 240);
                        for (int j = first; j < fullHistory.size(); ++j)
                            values.append(fullHistory.at(j));
                    }
                    if (values.size() >= 2) {
                        for (QVariant &entry : values)
                            entry = RateUnits::toMBPerSecond(entry.toDouble());
                        QVariantMap series;
                        series.insert(QStringLiteral("direction"),
                                      id.endsWith(QLatin1String(".rx"))
                                          ? QStringLiteral("Download") : QStringLiteral("Upload"));
                        series.insert(QStringLiteral("values"), values);
                        series.insert(QStringLiteral("times"), selectedTimes);
                        networkSeriesByDevice[device].append(series);
                    }
                }
            }
            // History is optional and explicitly prioritized by meaning.
            // A disk capacity percentage is never used as an activity graph.
            const int rank = graphRank(id, group.id);
            if (rank < group.summaryRank && rank < 999
                && m_source->data(idx, LocalSensors::AvailableRole).toBool()) {
                const QVariantList history = m_source->data(idx, LocalSensors::HistoryRole).toList();
                if (history.size() >= 2) {
                    const QVariantList times = m_source->data(idx, LocalSensors::HistoryTimeRole).toList();
                    const int seconds = m_graphPreferences ? m_graphPreferences->historySeconds() : 60;
                    const QVariantList selected = !times.isEmpty()
                        ? GraphValues::windowed(history, times, seconds) : history;
                    if (selected.size() >= 2) {
                        group.summaryHistory = selected;
                        group.summaryTimes = !times.isEmpty()
                            ? GraphValues::windowed(times, times, seconds) : QVariantList{};
                        group.summaryRank = rank;
                        group.summaryLabel = graphLabel(id, group.id);
                        group.summaryUnit = isRateGraph(id) ? SummaryUnit::MBPerSecond
                            : id.endsWith(QLatin1String(".temperature")) ? SummaryUnit::Celsius
                            : SummaryUnit::Percent;
                        if (group.id == QLatin1String("disk"))
                            group.summaryLabel.prepend(heading + QStringLiteral(" · "));
                        else if (group.id == QLatin1String("network"))
                            group.summaryLabel.prepend(device + QStringLiteral(" · "));
                        if (isRateGraph(id)) {
                            for (QVariant &entry : group.summaryHistory)
                                entry = RateUnits::toMBPerSecond(entry.toDouble());
                        }
                    }
                }
            }
            break;
        }
    }

    // Network Standard mode: annotate both rate rows with the same scale for
    // their adapter, using their current/recent sensor values in KiB/s.
    // Network Line mode: use Download/Upload histories from ONE adapter, never
    // silently mixing the first RX of one adapter with TX of another.
    for (auto &group : groups) {
        if (group.id != QLatin1String("network")) continue;
        for (int i = 0; i < group.metrics.size(); ++i) {
            QVariantMap metric = group.metrics.at(i).toMap();
            const QString id = metric.value(QStringLiteral("id")).toString();
            if (!id.endsWith(QLatin1String(".rx")) && !id.endsWith(QLatin1String(".tx")))
                continue;
            const QString device = metric.value(QStringLiteral("device")).toString();
            const double scale = RateUnits::activityScaleKiBPerSecond(networkPeaks.value(device));
            metric.insert(QStringLiteral("activityScale"), scale);
            bool anotherRateForDevice = false;
            for (int j = i + 1; j < group.metrics.size(); ++j) {
                const QVariantMap later = group.metrics.at(j).toMap();
                const QString laterId = later.value(QStringLiteral("id")).toString();
                if (later.value(QStringLiteral("device")).toString() == device
                    && (laterId.endsWith(QLatin1String(".rx"))
                        || laterId.endsWith(QLatin1String(".tx")))) {
                    anotherRateForDevice = true;
                    break;
                }
            }
            if (!anotherRateForDevice)
                metric.insert(QStringLiteral("activityScaleDisplay"),
                              RateUnits::formatKiBPerSecond(scale));
            group.metrics[i] = metric;
        }
        for (const QString &device : networkDeviceOrder) {
            const QVariantList series = networkSeriesByDevice.value(device);
            if (series.isEmpty()) continue;
            // Stable drawing order: download blue, upload teal.
            for (const QString &direction : {QStringLiteral("Download"), QStringLiteral("Upload")}) {
                for (const QVariant &entry : series) {
                    if (entry.toMap().value(QStringLiteral("direction")).toString() == direction) {
                        group.networkSeries.append(entry);
                        break;
                    }
                }
            }
            if (!group.networkSeries.isEmpty()) {
                group.summaryLabel = device + QStringLiteral(" · Transfer activity (MB/s)");
                group.summaryUnit = SummaryUnit::MBPerSecond;
                break;
            }
        }
    }

    // The sampler publishes all volume-capacity values before volume I/O.
    // Group drive readings by mount point so each drive's rates stay directly
    // below its own capacity values. Preserve source order within each drive,
    // including the first-reading deviceHeader and metric IDs for refreshes.
    for (auto &group : groups) {
        if (group.id != QLatin1String("disk")) continue;
        QVector<int> order;
        order.reserve(group.metrics.size());
        for (int i = 0; i < group.metrics.size(); ++i) order.append(i);
        std::stable_sort(order.begin(), order.end(), [&group](int a, int b) {
            const QString left = group.metrics.at(a).toMap().value(QStringLiteral("device")).toString();
            const QString right = group.metrics.at(b).toMap().value(QStringLiteral("device")).toString();
            if (left == right) return false;
            if (left == QLatin1String("/")) return true;
            if (right == QLatin1String("/")) return false;
            return QString::compare(left, right, Qt::CaseInsensitive) < 0;
        });
        QVariantList orderedMetrics;
        QStringList orderedIds;
        for (const int index : order) {
            orderedMetrics.append(group.metrics.at(index));
            orderedIds.append(group.metricIds.at(index));
        }
        group.metrics = std::move(orderedMetrics);
        group.metricIds = std::move(orderedIds);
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
        for (int i = 0; i < next.size(); ++i) {
            const auto &old = m_groups[i];
            const auto &updated = next[i];
            QList<int> roles;
            if (old.title != updated.title) roles.append(TitleRole);
            if (old.hardwareName != updated.hardwareName) roles.append(HardwareNameRole);
            if (old.metrics != updated.metrics) roles.append(MetricsRole);
            if (old.summaryHistory != updated.summaryHistory) roles.append(SummaryHistoryRole);
            if (old.summaryTimes != updated.summaryTimes) roles.append(SummaryTimesRole);
            if (old.summaryLabel != updated.summaryLabel) roles.append(SummaryLabelRole);
            if (old.summaryUnit != updated.summaryUnit) roles.append(SummaryUnitRole);
            if (old.networkSeries != updated.networkSeries) roles.append(NetworkSeriesRole);
            m_groups[i] = std::move(next[i]);
            if (!roles.isEmpty()) Q_EMIT dataChanged(index(i), index(i), roles);
        }
    }
}
