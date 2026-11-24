#include "GraphPreferences.h"
#include "GraphValues.h"
#include "SettingsPaths.h"

#include <cmath>

namespace {
QString defaultPath()
{
    return SettingsPaths::filePath(QStringLiteral("graphs.ini"));
}
QString colorKey(const QString &group)
{
    return QStringLiteral("sections/") + group + QStringLiteral("/color");
}
QString visibleKey(const QString &group)
{
    return QStringLiteral("sections/") + group + QStringLiteral("/visible");
}
QString modeKey(const QString &group)
{
    return QStringLiteral("sections/") + group + QStringLiteral("/visualization");
}
bool validMode(const QString &mode)
{
    return mode == QLatin1String("standard") || mode == QLatin1String("line")
        || mode == QLatin1String("none");
}
}

GraphPreferences::GraphPreferences(const QString &settingsPath, QObject *parent)
    : QObject(parent),
      m_settings(settingsPath.isEmpty() ? defaultPath() : settingsPath, QSettings::IniFormat)
{
    const QString color = GraphValues::normalizeColor(
        m_settings.value(QStringLiteral("graph/color"), m_color).toString());
    if (!color.isEmpty()) m_color = color;
    m_thickness = GraphValues::clampWidth(
        m_settings.value(QStringLiteral("graph/thickness"), m_thickness).toDouble());
    m_grid = m_settings.value(QStringLiteral("graph/grid"), false).toBool();
    m_visible = m_settings.value(QStringLiteral("graph/visible"), true).toBool();
    const int history = m_settings.value(QStringLiteral("graph/historySeconds"), 60).toInt();
    if (GraphValues::validHistory(history)) m_history = history;
}

void GraphPreferences::notifyChanged()
{
    syncSettings();
    ++m_revision;
    Q_EMIT changed();
}

void GraphPreferences::setGlobalColor(const QString &color)
{
    const QString normalized = GraphValues::normalizeColor(color);
    if (normalized.isEmpty() || normalized == m_color) return;
    m_color = normalized;
    m_settings.setValue(QStringLiteral("graph/color"), normalized);
    notifyChanged();
}

void GraphPreferences::setLineThickness(double thickness)
{
    if (!std::isfinite(thickness)) return;
    const double bounded = GraphValues::clampWidth(thickness);
    if (bounded == m_thickness) return;
    m_thickness = bounded;
    m_settings.setValue(QStringLiteral("graph/thickness"), bounded);
    notifyChanged();
}

void GraphPreferences::setGridVisible(bool visible)
{
    if (visible == m_grid) return;
    m_grid = visible;
    m_settings.setValue(QStringLiteral("graph/grid"), visible);
    notifyChanged();
}

void GraphPreferences::setGraphsVisible(bool visible)
{
    if (visible == m_visible) return;
    m_visible = visible;
    m_settings.setValue(QStringLiteral("graph/visible"), visible);
    notifyChanged();
}

void GraphPreferences::setHistorySeconds(int seconds)
{
    if (!GraphValues::validHistory(seconds) || seconds == m_history) return;
    m_history = seconds;
    m_settings.setValue(QStringLiteral("graph/historySeconds"), seconds);
    notifyChanged();
}

QString GraphPreferences::colorFor(const QString &group) const
{
    if (!GraphValues::validGroup(group)) return m_color;
    const QString override = GraphValues::normalizeColor(
        m_settings.value(colorKey(group)).toString());
    return override.isEmpty() ? m_color : override;
}

bool GraphPreferences::hasColorOverride(const QString &group) const
{
    return GraphValues::validGroup(group)
        && !GraphValues::normalizeColor(m_settings.value(colorKey(group)).toString()).isEmpty();
}

void GraphPreferences::setSectionColor(const QString &group, const QString &color)
{
    if (!GraphValues::validGroup(group)) return;
    const QString normalized = GraphValues::normalizeColor(color);
    if (normalized.isEmpty() || (hasColorOverride(group) && colorFor(group) == normalized)) return;
    m_settings.setValue(colorKey(group), normalized);
    notifyChanged();
}

void GraphPreferences::clearSectionColor(const QString &group)
{
    if (!GraphValues::validGroup(group) || !m_settings.contains(colorKey(group))) return;
    m_settings.remove(colorKey(group));
    notifyChanged();
}

bool GraphPreferences::sectionEnabled(const QString &group) const
{
    return !GraphValues::validGroup(group) || m_settings.value(visibleKey(group), true).toBool();
}

void GraphPreferences::setSectionEnabled(const QString &group, bool enabled)
{
    if (!GraphValues::validGroup(group) || sectionEnabled(group) == enabled) return;
    m_settings.setValue(visibleKey(group), enabled);
    notifyChanged();
}

QString GraphPreferences::visualizationModeFor(const QString &group) const
{
    if (!GraphValues::validGroup(group) || !sectionEnabled(group))
        return QStringLiteral("none");
    // Existing graph colour/history settings remain untouched. An explicit
    // legacy section-hidden preference still hides its visualization.
    const QString mode = m_settings.value(modeKey(group), QStringLiteral("standard")).toString();
    return mode == QLatin1String("line") ? mode : QStringLiteral("standard");
}

void GraphPreferences::setVisualizationModeFor(const QString &group, const QString &mode)
{
    if (!GraphValues::validGroup(group) || !validMode(mode)
        || visualizationModeFor(group) == mode) return;
    m_settings.setValue(modeKey(group), mode);
    m_settings.setValue(visibleKey(group), mode != QLatin1String("none"));
    notifyChanged();
}

void GraphPreferences::restoreDefaults()
{
    m_settings.clear(); // Only graphs.ini. Other app preferences remain untouched.
    m_color = QStringLiteral("#67B7F7");
    m_thickness = 1.5;
    m_grid = false;
    m_visible = true;
    m_history = 60;
    notifyChanged();
}

// QSettings::status reports the first error encountered in this session.
bool GraphPreferences::settingsError() const
{
    return m_settings.status() != QSettings::NoError;
}

void GraphPreferences::syncSettings()
{
    m_settings.sync();
    Q_EMIT settingsErrorChanged();
}
