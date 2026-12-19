#include "AutostartController.h"
#include "DockController.h"
#include "DriveProbe.h"
#include "ExternalIp.h"
#include "ExternalLinks.h"
#include "GroupedSensorsModel.h"
#include "GraphPreferences.h"
#include "LocalSensors.h"
#include "MonitoringPreferences.h"
#include "UpdateChecker.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QIcon>
#include <QSize>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSortFilterProxyModel>
#include <QRegularExpression>
#include <QDebug>
#include <QCoreApplication>
#include <QFile>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    // Private, headless helper mode. No QML, preferences, network or Wayland
    // connection is created before the potentially blocking filesystem scan.
    if (argc >= 2 && (std::strcmp(argv[1], DriveStorage::ProbeArgument) == 0
                   || std::strcmp(argv[1], DriveStorage::LegacyProbeArgument) == 0)) {
        // A running older GUI must not consume a newer incompatible reply.
        if (argc != 4 || std::strcmp(argv[1], DriveStorage::ProbeArgument) != 0) return 2;
        QCoreApplication app(argc, argv);
        // Spawned helpers inherit the locked open-file description. Direct
        // invocation (e.g. CTest) must obtain one of the same global slots.
        int lock = DriveStorage::WorkerLockFd;
        if (!DriveStorage::validInheritedWorkerSlot(lock)) lock = DriveStorage::acquireWorkerSlot();
        if (lock < 0) return 1;
        if (::fcntl(lock, F_SETFD, FD_CLOEXEC) < 0) return 1;
        const QByteArray result = DriveStorage::scanVolume(QFile::decodeName(argv[2]), QString::fromLatin1(argv[3]));
        if (result.isEmpty() || result.size() > DriveStorage::MaxReplyBytes) return 1;
        QFile output;
        if (!output.open(stdout, QIODevice::WriteOnly)) return 1;
        return output.write(result) == result.size() && output.flush() ? 0 : 1;
    }
    // Required for transparent Qt Quick surfaces on Wayland. Must precede all QQuickWindow creation.
    QQuickWindow::setDefaultAlphaBuffer(true);
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Sidebar Diagnostics for KDE Plasma"));
    app.setApplicationVersion(QString::fromLatin1(SIDEBAR_VERSION));
    // On native Wayland, KWin already resolves this desktop ID to the
    // correctly registered hicolor app icon. Qt 6.10's explicit per-window
    // pixmap transfer (xdg-toplevel-icon-v1) can distort the translucent
    // title-bar image; do not send an overriding buffer on Wayland.
    // Keep the bundled icon for X11/other platforms as a fallback.
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.jpetovello.SidebarDiagnostics"));
    const bool isWayland = QGuiApplication::platformName().startsWith(QStringLiteral("wayland"));
    QIcon appIcon;
    if (!isWayland) {
        appIcon.addFile(QStringLiteral(":/sidebar/icons/app/icon-32.png"), QSize(32, 32));
        appIcon.addFile(QStringLiteral(":/sidebar/icons/app/icon-64.png"), QSize(64, 64));
        appIcon.addFile(QStringLiteral(":/sidebar/icons/app/icon-128.png"), QSize(128, 128));
        appIcon.addFile(QStringLiteral(":/sidebar/icons/app/icon-256.png"), QSize(256, 256));
        app.setWindowIcon(appIcon);
    }

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Read-only hardware-monitoring sidebar for KDE Plasma"));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption layerOption(QStringLiteral("layer-shell"), QStringLiteral("Use native Wayland layer shell (opt-in)."));
    const QCommandLineOption reserveOption(QStringLiteral("reserve-space"), QStringLiteral("Reserve workspace (requires --layer-shell)."));
    const QCommandLineOption noReserveOption(QStringLiteral("no-reserve-space"), QStringLiteral("Use overlay mode; do not reserve workspace."));
    const QCommandLineOption edgeOption(QStringLiteral("edge"), QStringLiteral("Sidebar edge: left or right."), QStringLiteral("side"));
    const QCommandLineOption widthOption(QStringLiteral("width"), QStringLiteral("Initial sidebar width: 220–600 pixels."), QStringLiteral("pixels"));
    const QCommandLineOption screenOption(QStringLiteral("screen"), QStringLiteral("Screen index (0-based; temporary until persistent IDs are validated)."), QStringLiteral("index"));
    const QCommandLineOption noIpOption(QStringLiteral("no-public-ip"), QStringLiteral("Block public IPv4 requests regardless of the saved preference."));
    for (const QCommandLineOption &option : {layerOption, reserveOption, noReserveOption, edgeOption, widthOption, screenOption, noIpOption}) {
        parser.addOption(option);
    }
    parser.process(app);

    if (parser.isSet(reserveOption) && (parser.isSet(noReserveOption) || !parser.isSet(layerOption))) {
        qCritical() << "--reserve-space requires --layer-shell and conflicts with --no-reserve-space";
        return 2;
    }
    if (parser.isSet(layerOption)) {
        if (!QGuiApplication::platformName().contains(QStringLiteral("wayland"), Qt::CaseInsensitive)) {
            qCritical() << "--layer-shell needs the Wayland Qt platform";
            return 2;
        }
#ifndef SIDEBAR_HAS_LAYER_SHELL
        qCritical() << "LayerShellQt development files unavailable at build time; no docking attempted";
        return 2;
#endif
    }

    DockController dock(parser.isSet(layerOption));
    if (parser.isSet(edgeOption)) {
        if (parser.value(edgeOption) != QStringLiteral("left") && parser.value(edgeOption) != QStringLiteral("right")) {
            qCritical() << "--edge must be left or right";
            return 2;
        }
        dock.setEdge(parser.value(edgeOption));
    }
    if (parser.isSet(widthOption)) {
        bool ok = false;
        const int width = parser.value(widthOption).toInt(&ok);
        if (!ok || width < 220 || width > 600) {
            qCritical() << "--width must be between 220 and 600";
            return 2;
        }
        dock.setPanelWidth(width);
    }
    if (parser.isSet(screenOption)) {
        bool ok = false;
        const int index = parser.value(screenOption).toInt(&ok);
        if (!ok || index < 0 || index >= QGuiApplication::screens().size()) {
            qCritical() << "Invalid --screen; available screens:" << QGuiApplication::screens().size();
            return 2;
        }
        dock.setScreenIndex(index);
    }
    if (parser.isSet(reserveOption)) dock.setReserveSpace(true);
    if (parser.isSet(noReserveOption)) dock.setReserveSpace(false);

    ExternalLinks externalLinks;
    LocalSensors sensors;
    // Settings only creates metric delegates for its own hardware family.
    QSortFilterProxyModel cpuMetrics, memoryMetrics, gpuMetrics;
    const auto configureMetrics = [&sensors](QSortFilterProxyModel &model, const QString &pattern) {
        model.setFilterRole(LocalSensors::SensorIdRole);
        model.setFilterRegularExpression(QRegularExpression(pattern));
        model.setSourceModel(&sensors);
    };
    configureMetrics(cpuMetrics, QStringLiteral(R"(^cpu\.(?!core\.))"));
    configureMetrics(memoryMetrics, QStringLiteral(R"(^memory\.)"));
    configureMetrics(gpuMetrics, QStringLiteral(R"(^gpu\.)"));
    MonitoringPreferences preferences;
    GraphPreferences graphPreferences;
    UpdateChecker updateChecker(app.applicationVersion());
    GroupedSensorsModel groupedSensors(&sensors, &preferences, &graphPreferences);
    const bool permitPublicIp = !parser.isSet(noIpOption);
    groupedSensors.setPublicIpAllowed(permitPublicIp);
    const auto updateHardwareLabels = [&]() {
        groupedSensors.setHardwareNames(
            preferences.hardwareDisplayName(QStringLiteral("CPU"), sensors.cpuHardwareId(),
                                            sensors.cpuModelName()),
            preferences.hardwareDisplayName(QStringLiteral("GPU"), sensors.gpuHardwareId(),
                                            sensors.gpuModelName()));
    };
    updateHardwareLabels();
    QObject::connect(&sensors, &LocalSensors::hardwareNamesChanged, &groupedSensors,
                     updateHardwareLabels);
    QObject::connect(&preferences, &MonitoringPreferences::changed, &groupedSensors,
                     updateHardwareLabels);
    QObject::connect(&sensors, &LocalSensors::drivesChanged, &preferences,
                     [&sensors, &preferences]() {
        preferences.setDiscoveredDrives(sensors.driveMounts());
    });
    preferences.setDiscoveredDrives(sensors.driveMounts());
    QObject::connect(&sensors, &LocalSensors::networkAdaptersChanged, &preferences,
                     [&sensors, &preferences]() {
        preferences.setDiscoveredAdapters(sensors.networkAdapters(),
                                          sensors.physicalNetworkAdapters());
    });
    ExternalIp externalIp(permitPublicIp && preferences.publicIpVisible()
                          && preferences.categoryEnabled(QStringLiteral("Network")));
    const auto updatePublicIp = [&]() {
        externalIp.setEnabled(permitPublicIp && preferences.publicIpVisible()
                             && preferences.categoryEnabled(QStringLiteral("Network")));
    };
    QObject::connect(&preferences, &MonitoringPreferences::changed,
                     &externalIp, updatePublicIp);
    AutostartController autostart;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("autostart"), &autostart);
    engine.rootContext()->setContextProperty(QStringLiteral("sensorsModel"), &sensors);
    engine.rootContext()->setContextProperty(QStringLiteral("cpuMetrics"), &cpuMetrics);
    engine.rootContext()->setContextProperty(QStringLiteral("memoryMetrics"), &memoryMetrics);
    engine.rootContext()->setContextProperty(QStringLiteral("gpuMetrics"), &gpuMetrics);
    engine.rootContext()->setContextProperty(QStringLiteral("groupedSensors"), &groupedSensors);
    engine.rootContext()->setContextProperty(QStringLiteral("monitorPrefs"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("graphPrefs"), &graphPreferences);
    engine.rootContext()->setContextProperty(QStringLiteral("updateChecker"), &updateChecker);
    engine.rootContext()->setContextProperty(QStringLiteral("publicIp"), &externalIp);
    engine.rootContext()->setContextProperty(QStringLiteral("externalLinks"), &externalLinks);
    engine.rootContext()->setContextProperty(QStringLiteral("dock"), &dock);
    engine.loadFromModule(QStringLiteral("SidebarDiagnosticsLinux"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        qCritical() << "Unable to load the QML interface";
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window || !dock.attachWindow(window)) {
        qCritical() << "Unable to configure QML window / optional layer shell";
        return 1;
    }
    // The Settings window must also use KWin's desktop-entry icon on Wayland.
    // Assign explicit pixmaps only on platforms where that path is needed.
    if (!isWayland) {
        for (QWindow *appWindow : QGuiApplication::allWindows())
            appWindow->setIcon(appIcon);
    }
    window->show();
    return app.exec();
}
