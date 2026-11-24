#pragma once

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QVariant>

class QQuickWindow;
class QScreen;
class QSettings;
namespace LayerShellQt { class Window; }

// Handles preview geometry and optional LayerShellQt configuration.
// All persistent settings are stored alongside the project, never under ~/.config.
class DockController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool settingsError READ settingsError NOTIFY settingsErrorChanged)
    Q_PROPERTY(int panelWidth READ panelWidth WRITE setPanelWidth NOTIFY panelWidthChanged)
    Q_PROPERTY(int bottomPanelClearance READ bottomPanelClearance WRITE setBottomPanelClearance NOTIFY bottomPanelClearanceChanged)
    Q_PROPERTY(bool reserveSpace READ reserveSpace WRITE setReserveSpace NOTIFY reserveSpaceChanged)
    Q_PROPERTY(QString edge READ edge WRITE setEdge NOTIFY edgeChanged)
    Q_PROPERTY(int screenIndex READ screenIndex WRITE setScreenIndex NOTIFY screenIndexChanged)
    Q_PROPERTY(QStringList screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(bool layerMode READ layerMode CONSTANT)
    Q_PROPERTY(QString dockingState READ dockingState NOTIFY dockingStateChanged)
    Q_PROPERTY(QString appearanceMode READ appearanceMode WRITE setAppearanceMode NOTIFY appearanceModeChanged)
    Q_PROPERTY(int backgroundOpacity READ backgroundOpacity WRITE setBackgroundOpacity NOTIFY backgroundOpacityChanged)
    Q_PROPERTY(int cardOpacity READ cardOpacity WRITE setCardOpacity NOTIFY cardOpacityChanged)
    Q_PROPERTY(int sectionIconSize READ sectionIconSize WRITE setSectionIconSize NOTIFY sectionIconSizeChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY fontFamilyChanged)
    Q_PROPERTY(int fontPixelSize READ fontPixelSize WRITE setFontPixelSize NOTIFY fontPixelSizeChanged)
    Q_PROPERTY(QString textColor READ textColor WRITE setTextColor NOTIFY textColorChanged)
    Q_PROPERTY(QString alertTextColor READ alertTextColor WRITE setAlertTextColor NOTIFY alertTextColorChanged)
    Q_PROPERTY(QString textAlignment READ textAlignment WRITE setTextAlignment NOTIFY textAlignmentChanged)
    Q_PROPERTY(int settingsWindowWidth READ settingsWindowWidth CONSTANT)
    Q_PROPERTY(int settingsWindowHeight READ settingsWindowHeight CONSTANT)
public:
    bool settingsError() const;
    explicit DockController(bool layerMode, QObject *parent = nullptr);

    int panelWidth() const { return m_panelWidth; }
    int bottomPanelClearance() const { return m_bottomPanelClearance; }
    bool reserveSpace() const { return m_reserveSpace; }
    QString edge() const { return m_edge; }
    int screenIndex() const { return m_screenIndex; }
    QStringList screens() const { return m_screens; }
    bool layerMode() const { return m_layerMode; }
    QString dockingState() const;
    QString appearanceMode() const { return m_appearanceMode; }
    int backgroundOpacity() const { return m_backgroundOpacity; }
    int cardOpacity() const { return m_cardOpacity; }
    int sectionIconSize() const { return m_sectionIconSize; }
    QString fontFamily() const { return m_fontFamily; }
    int fontPixelSize() const { return m_fontPixelSize; }
    QString textColor() const { return m_textColor; }
    QString alertTextColor() const { return m_alertTextColor; }
    QString textAlignment() const { return m_textAlignment; }
    int settingsWindowWidth() const { return m_settingsWindowWidth; }
    int settingsWindowHeight() const { return m_settingsWindowHeight; }
    // Persist the user's Settings-window size in the project only, never KDE.
    Q_INVOKABLE void saveSettingsWindowSize(int width, int height);

    void setPanelWidth(int width);
    void setBottomPanelClearance(int pixels);
    void setAppearanceMode(const QString &mode);
    void setBackgroundOpacity(int percent);
    void setCardOpacity(int percent);
    void setSectionIconSize(int px);
    void setFontFamily(const QString &family);
    void setFontPixelSize(int size);
    void setTextColor(const QString &color);
    void setAlertTextColor(const QString &color);
    void setTextAlignment(const QString &alignment);
    void setReserveSpace(bool reserve);
    void setEdge(const QString &edge);
    void setScreenIndex(int index);
    bool attachWindow(QQuickWindow *window);

Q_SIGNALS:
    void settingsErrorChanged();
    void panelWidthChanged();
    void bottomPanelClearanceChanged();
    void reserveSpaceChanged();
    void edgeChanged();
    void screenIndexChanged();
    void screensChanged();
    void dockingStateChanged();
    void appearanceModeChanged();
    void backgroundOpacityChanged();
    void cardOpacityChanged();
    void sectionIconSizeChanged();
    void fontFamilyChanged();
    void fontPixelSizeChanged();
    void textColorChanged();
    void alertTextColorChanged();
    void textAlignmentChanged();

private:
    void syncSettings();
    void updateLayerShell();
    void updateScreens();
    void queueScreenUpdate();
    void applyScreen(QScreen *screen);
    void persist(const QString &key, const QVariant &value);

    bool m_layerMode;
    int m_panelWidth = 320;
    int m_bottomPanelClearance = 56;
    bool m_reserveSpace = false;
    QString m_edge = QStringLiteral("right");
    int m_screenIndex = 0;
    QString m_appearanceMode = QStringLiteral("floating");
    int m_backgroundOpacity = 75;
    int m_cardOpacity = 85;
    int m_sectionIconSize = 20;
    int m_settingsWindowWidth = 960;
    int m_settingsWindowHeight = 1160;
    QString m_fontFamily;
    int m_fontPixelSize = 12;
    QString m_textColor = QStringLiteral("#e6edf5");
    QString m_alertTextColor = QStringLiteral("#ff4136");
    QString m_textAlignment = QStringLiteral("left");
    QStringList m_screens;
    QPointer<QScreen> m_targetScreen;
    bool m_screenInitialized = false;
    bool m_screenUpdateQueued = false;
    QQuickWindow *m_window = nullptr;
    QSettings *m_settings = nullptr;
    LayerShellQt::Window *m_layer = nullptr;
};
