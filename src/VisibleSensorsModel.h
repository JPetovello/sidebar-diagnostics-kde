#pragma once

#include <QSortFilterProxyModel>

class MonitoringPreferences;

class VisibleSensorsModel final : public QSortFilterProxyModel {
    Q_OBJECT
public:
    explicit VisibleSensorsModel(MonitoringPreferences *preferences, QObject *parent = nullptr);
protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
private:
    MonitoringPreferences *m_preferences;
};
