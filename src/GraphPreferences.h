#pragma once

#include <QObject>
#include <QSettings>
#include <QString>

// Application-local graph preferences, independent of dock geometry and KDE.
class GraphPreferences final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool settingsError READ settingsError NOTIFY settingsErrorChanged)
    Q_PROPERTY(QString globalColor READ globalColor WRITE setGlobalColor NOTIFY changed)
    Q_PROPERTY(double lineThickness READ lineThickness WRITE setLineThickness NOTIFY changed)
    Q_PROPERTY(bool gridVisible READ gridVisible WRITE setGridVisible NOTIFY changed)
    Q_PROPERTY(bool graphsVisible READ graphsVisible WRITE setGraphsVisible NOTIFY changed)
    Q_PROPERTY(int historySeconds READ historySeconds WRITE setHistorySeconds NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)

public:
    bool settingsError() const;
    explicit GraphPreferences(const QString &settingsPath = {}, QObject *parent = nullptr);

    QString globalColor() const { return m_color; }
    double lineThickness() const { return m_thickness; }
    bool gridVisible() const { return m_grid; }
    bool graphsVisible() const { return m_visible; }
    int historySeconds() const { return m_history; }
    int revision() const { return m_revision; }

    void setGlobalColor(const QString &color);
    void setLineThickness(double thickness);
    void setGridVisible(bool visible);
    void setGraphsVisible(bool visible);
    void setHistorySeconds(int seconds);

    Q_INVOKABLE QString colorFor(const QString &group) const;
    Q_INVOKABLE bool hasColorOverride(const QString &group) const;
    Q_INVOKABLE void setSectionColor(const QString &group, const QString &color);
    Q_INVOKABLE void clearSectionColor(const QString &group);
    Q_INVOKABLE bool sectionEnabled(const QString &group) const;
    Q_INVOKABLE QString visualizationModeFor(const QString &group) const;
    Q_INVOKABLE void setVisualizationModeFor(const QString &group, const QString &mode);
    Q_INVOKABLE void setSectionEnabled(const QString &group, bool enabled);
    Q_INVOKABLE void restoreDefaults();

Q_SIGNALS:
    void settingsErrorChanged();
    void changed();

private:
    void syncSettings();
    void notifyChanged();
    QSettings m_settings;
    QString m_color = QStringLiteral("#67B7F7");
    double m_thickness = 1.5;
    bool m_grid = false;
    bool m_visible = true;
    int m_history = 60;
    int m_revision = 0;
};
