#include "DockController.h"
#include "DockGeometry.h"
#include "AppearanceValues.h"
#include "TypographyValues.h"

#include <QCoreApplication>
#include <QDir>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QMargins>
#include <QQuickWindow>
#include <QScreen>
#include <QSettings>
#include <QVariant>
#include <QDebug>
#include <QtGlobal>
#include <algorithm>

#ifdef SIDEBAR_HAS_LAYER_SHELL
#include <LayerShellQt/Window>
#endif

DockController::DockController(bool layerMode, QObject *parent)
    : QObject(parent), m_layerMode(layerMode)
{
    QDir project(QCoreApplication::applicationDirPath());
    project.cdUp(); // build/ -> project root
    project.mkpath(QStringLiteral(".runtime/config"));
    m_settings = new QSettings(project.filePath(QStringLiteral(".runtime/config/sidebar-diagnostics.ini")),
                               QSettings::IniFormat, this);
    // Persistent UI geometry is independent of docking and appearance. Qt/QML
    // limits the displayed size to the current screen and Appearance content.
    // Any undersized geometry saved by v0.0.15 is rejected at load time.
    m_settingsWindowWidth = std::clamp(
        m_settings->value(QStringLiteral("ui/settingsWindowWidth"), 960).toInt(), 960, 4096);
    m_settingsWindowHeight = std::clamp(
        m_settings->value(QStringLiteral("ui/settingsWindowHeight"), 1160).toInt(), 1160, 4096);
    m_panelWidth = DockGeometry::clampWidth(m_settings->value(QStringLiteral("dock/width"), 320).toInt());
    m_bottomPanelClearance = DockGeometry::clampBottomPanelClearance(
        m_settings->value(QStringLiteral("dock/bottomPanelClearance"),
                          DockGeometry::defaultBottomPanelClearance).toInt());
    m_reserveSpace = m_settings->value(QStringLiteral("dock/reserve"), false).toBool();
    const QString storedEdge = m_settings->value(QStringLiteral("dock/edge"), QStringLiteral("right")).toString();
    if (storedEdge == QStringLiteral("left") || storedEdge == QStringLiteral("right")) {
        m_edge = storedEdge;
    }
    m_screenIndex = m_settings->value(QStringLiteral("dock/screen"), 0).toInt();
    const QString savedMode = m_settings->value(QStringLiteral("appearance/mode"),
                                               QStringLiteral("floating")).toString();
    if (AppearanceValues::isModeValid(savedMode)) m_appearanceMode = savedMode;
    m_backgroundOpacity = AppearanceValues::clampOpacity(
        m_settings->value(QStringLiteral("appearance/backgroundOpacity"), 75).toInt());
    m_cardOpacity = AppearanceValues::clampOpacity(
        m_settings->value(QStringLiteral("appearance/cardOpacity"), 85).toInt());
    m_sectionIconSize = AppearanceValues::clampIconSize(
        m_settings->value(QStringLiteral("appearance/sectionIconSize"), 20).toInt());

    // Typeface choices are presentation-only and live beside the other appearance
    // settings inside the development project (never in system-wide configuration).
    const QString systemFont = QGuiApplication::font().family();
    m_fontFamily = m_settings->value(QStringLiteral("appearance/fontFamily"), systemFont).toString();
    if (m_fontFamily.trimmed().isEmpty() ||
        !QFontDatabase::families().contains(m_fontFamily)) m_fontFamily = systemFont;
    m_fontPixelSize = TypographyValues::clampFontPixelSize(
        m_settings->value(QStringLiteral("appearance/fontPixelSize"), 12).toInt());
    const QString textRgb = TypographyValues::normalizeRgb(
        m_settings->value(QStringLiteral("appearance/textColor"), m_textColor).toString());
    if (!textRgb.isEmpty()) m_textColor = textRgb;
    const QString alertRgb = TypographyValues::normalizeRgb(
        m_settings->value(QStringLiteral("appearance/alertTextColor"), m_alertTextColor).toString());
    if (!alertRgb.isEmpty()) m_alertTextColor = alertRgb;
    const QString savedAlignment = m_settings->value(
        QStringLiteral("appearance/textAlignment"), m_textAlignment).toString();
    if (TypographyValues::validAlignment(savedAlignment)) m_textAlignment = savedAlignment;
    updateScreens();
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *) { updateScreens(); });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *) { updateScreens(); });
}

QString DockController::dockingState() const
{
    if (!m_layerMode) return QStringLiteral("Window preview — no desktop space reserved");
    return m_reserveSpace ? QStringLiteral("Wayland dock — workspace reserved")
                          : QStringLiteral("Wayland dock — overlay (no reservation)");
}

void DockController::persist(const QString &key, const QVariant &value)
{
    m_settings->setValue(key, value);
    m_settings->sync();
}

void DockController::saveSettingsWindowSize(int width, int height)
{
    // These values are display geometry only and never affect layer-shell.
    width = std::clamp(width, 960, 4096);
    height = std::clamp(height, 1160, 4096);
    if (width == m_settingsWindowWidth && height == m_settingsWindowHeight) return;
    m_settingsWindowWidth = width;
    m_settingsWindowHeight = height;
    m_settings->setValue(QStringLiteral("ui/settingsWindowWidth"), width);
    m_settings->setValue(QStringLiteral("ui/settingsWindowHeight"), height);
    m_settings->sync();
}

void DockController::setPanelWidth(int width)
{
    width = DockGeometry::clampWidth(width);
    if (width == m_panelWidth) return;
    m_panelWidth = width;
    persist(QStringLiteral("dock/width"), width);
    if (m_window) m_window->setWidth(width);
    updateLayerShell();
    Q_EMIT panelWidthChanged();
}

void DockController::setBottomPanelClearance(int pixels)
{
    pixels = DockGeometry::clampBottomPanelClearance(pixels);
    if (pixels == m_bottomPanelClearance) return;
    m_bottomPanelClearance = pixels;
    persist(QStringLiteral("dock/bottomPanelClearance"), pixels);
    updateLayerShell();
    Q_EMIT bottomPanelClearanceChanged();
}

void DockController::setAppearanceMode(const QString &mode)
{
    if (!AppearanceValues::isModeValid(mode) || mode == m_appearanceMode) return;
    m_appearanceMode = mode;
    persist(QStringLiteral("appearance/mode"), mode);
    Q_EMIT appearanceModeChanged();
}

void DockController::setBackgroundOpacity(int percent)
{
    percent = AppearanceValues::clampOpacity(percent);
    if (percent == m_backgroundOpacity) return;
    m_backgroundOpacity = percent;
    persist(QStringLiteral("appearance/backgroundOpacity"), percent);
    Q_EMIT backgroundOpacityChanged();
}

void DockController::setCardOpacity(int percent)
{
    percent = AppearanceValues::clampOpacity(percent);
    if (percent == m_cardOpacity) return;
    m_cardOpacity = percent;
    persist(QStringLiteral("appearance/cardOpacity"), percent);
    Q_EMIT cardOpacityChanged();
}

void DockController::setSectionIconSize(int px)
{
    px = AppearanceValues::clampIconSize(px);
    if (px == m_sectionIconSize) return;
    m_sectionIconSize = px;
    persist(QStringLiteral("appearance/sectionIconSize"), px);
    Q_EMIT sectionIconSizeChanged();
}

void DockController::setFontFamily(const QString &family)
{
    const QString choice = family.trimmed();
    if (choice.isEmpty() || !QFontDatabase::families().contains(choice) || choice == m_fontFamily)
        return;
    m_fontFamily = choice;
    persist(QStringLiteral("appearance/fontFamily"), choice);
    Q_EMIT fontFamilyChanged();
}

void DockController::setFontPixelSize(int size)
{
    size = TypographyValues::clampFontPixelSize(size);
    if (size == m_fontPixelSize) return;
    m_fontPixelSize = size;
    persist(QStringLiteral("appearance/fontPixelSize"), size);
    Q_EMIT fontPixelSizeChanged();
}

void DockController::setTextColor(const QString &color)
{
    const QString rgb = TypographyValues::normalizeRgb(color);
    if (rgb.isEmpty() || rgb == m_textColor) return;
    m_textColor = rgb;
    persist(QStringLiteral("appearance/textColor"), rgb);
    Q_EMIT textColorChanged();
}

void DockController::setAlertTextColor(const QString &color)
{
    const QString rgb = TypographyValues::normalizeRgb(color);
    if (rgb.isEmpty() || rgb == m_alertTextColor) return;
    m_alertTextColor = rgb;
    persist(QStringLiteral("appearance/alertTextColor"), rgb);
    Q_EMIT alertTextColorChanged();
}

void DockController::setTextAlignment(const QString &alignment)
{
    if (!TypographyValues::validAlignment(alignment) || alignment == m_textAlignment) return;
    m_textAlignment = alignment;
    persist(QStringLiteral("appearance/textAlignment"), alignment);
    Q_EMIT textAlignmentChanged();
}

void DockController::setReserveSpace(bool reserve)
{
    if (reserve == m_reserveSpace) return;
    m_reserveSpace = reserve;
    persist(QStringLiteral("dock/reserve"), reserve);
    updateLayerShell();
    Q_EMIT reserveSpaceChanged();
    Q_EMIT dockingStateChanged();
}

void DockController::setEdge(const QString &edge)
{
    if (edge != QStringLiteral("left") && edge != QStringLiteral("right")) return;
    if (edge == m_edge) return;
    m_edge = edge;
    persist(QStringLiteral("dock/edge"), edge);
    updateLayerShell();
    Q_EMIT edgeChanged();
}

void DockController::setScreenIndex(int index)
{
    if (index < 0 || index >= QGuiApplication::screens().size()) return;
    if (index == m_screenIndex && m_window) return;
    m_screenIndex = index;
    persist(QStringLiteral("dock/screen"), index);
    QScreen *screen = QGuiApplication::screens().at(index);
    if (m_window) m_window->setScreen(screen);
#ifdef SIDEBAR_HAS_LAYER_SHELL
    if (m_layer) m_layer->setScreen(screen);
#endif
    Q_EMIT screenIndexChanged();
}

void DockController::updateScreens()
{
    QStringList list;
    const auto available = QGuiApplication::screens();
    for (int i = 0; i < available.size(); ++i) {
        QScreen *s = available.at(i);
        const QString name = s->name().isEmpty() ? QStringLiteral("Screen %1").arg(i + 1) : s->name();
        list << QStringLiteral("%1 (%2 × %3)").arg(name).arg(s->size().width()).arg(s->size().height());
    }
    m_screens = list;
    Q_EMIT screensChanged();
    if (m_screenIndex < 0 || m_screenIndex >= available.size()) {
        m_screenIndex = 0;
        Q_EMIT screenIndexChanged();
        if (!available.isEmpty() && m_window) {
            m_window->setScreen(available.first());
#ifdef SIDEBAR_HAS_LAYER_SHELL
            if (m_layer) m_layer->setScreen(available.first());
#endif
        }
    }
}

bool DockController::attachWindow(QQuickWindow *window)
{
    if (!window || QGuiApplication::screens().isEmpty()) return false;
    m_window = window;
    m_window->setScreen(QGuiApplication::screens().at(m_screenIndex));
    m_window->setWidth(m_panelWidth);
    if (!m_layerMode) return true;
#ifdef SIDEBAR_HAS_LAYER_SHELL
    // IMPORTANT: configure layer shell before window->show() creates the native surface.
    m_window->setFlags(Qt::FramelessWindowHint);
    m_layer = LayerShellQt::Window::get(m_window);
    if (!m_layer) return false;
    m_layer->setScope(QStringLiteral("sidebar-diagnostics-linux"));
    m_layer->setLayer(LayerShellQt::Window::LayerTop);
    m_layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityOnDemand);
    m_layer->setActivateOnShow(false);
    m_layer->setScreen(QGuiApplication::screens().at(m_screenIndex));
    updateLayerShell();
    return true;
#else
    return false;
#endif
}

void DockController::updateLayerShell()
{
#ifdef SIDEBAR_HAS_LAYER_SHELL
    if (!m_layer) return;
    const auto side = m_edge == QStringLiteral("left")
                          ? LayerShellQt::Window::AnchorLeft
                          : LayerShellQt::Window::AnchorRight;
    m_layer->setAnchors(LayerShellQt::Window::Anchors(
        LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | side));
    m_layer->setExclusiveEdge(side);
    // The sidebar must not cover the bottom auto-hiding Plasma panel.
    // Keep the top/bottom/side anchors so KWin stretches the layer surface
    // to the height remaining *above* this bottom margin.  The right/left
    // exclusive zone stays unchanged, so maximized windows still respect
    // the sidebar's reserved horizontal workspace.
    m_layer->setMargins(DockGeometry::bottomPanelMargins(m_bottomPanelClearance));
    m_layer->setDesiredSize(QSize(m_panelWidth, 0));
    m_layer->setExclusiveZone(DockGeometry::exclusiveZone(m_reserveSpace, m_panelWidth));
#endif
}
