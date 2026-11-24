#pragma once

#include <QAbstractItemModel>
#include <QAbstractListModel>
#include <QStringList>
#include <QVariantList>
#include <QVector>

class MonitoringPreferences;
class GraphPreferences;

// Transforms raw individual readings into five compact, reflowing hardware
// sections. The raw sensor model and saved preference format remain unchanged.
class GroupedSensorsModel final : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        GroupIdRole = Qt::UserRole + 1,
        TitleRole,
        HardwareNameRole,
        MetricsRole,
        SummaryHistoryRole,
        SummaryLabelRole,
        NetworkSeriesRole,
        SummaryTimesRole,
        SummaryUnitRole
    };

    // Graph scale is independent of the human-readable label.
    enum class SummaryUnit { None, Percent, Celsius, MBPerSecond };

    explicit GroupedSensorsModel(QAbstractItemModel *source,
                                 MonitoringPreferences *preferences,
                                 GraphPreferences *graphPreferences = nullptr,
                                 QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setHardwareNames(const QString &cpu, const QString &gpu);
    void setPublicIpAllowed(bool allowed);

private:
    struct Group {
        QString id;
        QString title;
        QString hardwareName;
        QVariantList metrics;
        QVariantList summaryHistory;
        QVariantList summaryTimes;
        QString summaryLabel;
        SummaryUnit summaryUnit = SummaryUnit::None;
        QVariantList networkSeries; // Download and Upload, same selected adapter.
        int summaryRank = 999;
        QStringList metricIds;
    };

    void queueRefresh();
    void refresh();
    QVector<Group> collectGroups() const;

    QAbstractItemModel *m_source;
    MonitoringPreferences *m_preferences;
    GraphPreferences *m_graphPreferences;
    QVector<Group> m_groups;
    QString m_cpuName;
    QString m_gpuName;
    bool m_refreshQueued = false;
    bool m_publicIpAllowed = true;
};
