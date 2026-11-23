#include "VisibleSensorsModel.h"
#include "LocalSensors.h"
#include "MonitoringPreferences.h"

VisibleSensorsModel::VisibleSensorsModel(MonitoringPreferences *preferences, QObject *parent)
    : QSortFilterProxyModel(parent), m_preferences(preferences)
{
    connect(m_preferences, &MonitoringPreferences::changed, this, [this]() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        beginFilterChange();
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
        invalidateFilter();
#endif
    });
}

bool VisibleSensorsModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    if (!sourceModel()) return false;
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    return m_preferences->shouldShow(
        sourceModel()->data(idx, LocalSensors::SensorIdRole).toString(),
        sourceModel()->data(idx, LocalSensors::CategoryRole).toString());
}
