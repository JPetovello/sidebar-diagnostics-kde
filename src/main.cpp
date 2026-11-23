#include "DockController.h"
#include "ExternalIp.h"
#include "GroupedSensorsModel.h"
#include "GraphPreferences.h"
#include "LocalSensors.h"
#include "MonitoringPreferences.h"
#include "VisibleSensorsModel.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QDebug>

int main(int argc, char *argv[])
{
    // Required for transparent Qt Quick surfaces on Wayland. Must precede all QQuickWindow creation.
    QQuickWindow::setDefaultAlphaBuffer(true);
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Sidebar Diagnostics for Linux"));
    app.setApplicationVersion(QStringLiteral("0.0.19"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Read-only KDE monitoring development prototype"));
    parser.addHelpOption();
    parser.addVersionOption();

    const QCommandLineOption layerOption(QStringLiteral("layer-shell"), QStringLiteral("Use native Wayland layer shell (opt-in)."));
    const QCommandLineOption reserveOption(QStringLiteral("reserve-space"), QStringLiteral("Reserve workspace (requires --layer-shell)."));
    const QCommandLineOption noReserveOption(QStringLiteral("no-reserve-space"), QStringLiteral("Use overlay mode; do not reserve workspace."));
    const QCommandLineOption edgeOption(QStringLiteral("edge"), QStringLiteral("Sidebar edge: left or right."), QStringLiteral("side"));
    const QCommandLineOption widthOption(QStringLiteral("width"), QStringLiteral("Initial sidebar width: 220–600 pixels."), QStringLiteral("pixels"));
    const QCommandLineOption screenOption(QStringLiteral("screen"), QStringLiteral("Screen index (0-based; temporary until persistent IDs are validated)."), QStringLiteral("index"));
    const QCommandLineOption noIpOption(QStringLiteral("no-public-ip"), QStringLiteral("Disable optional public IPv4 request."));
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

    LocalSensors sensors;
    MonitoringPreferences preferences;
    GraphPreferences graphPreferences;
    VisibleSensorsModel visibleSensors(&preferences);
    visibleSensors.setSourceModel(&sensors);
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
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("sensorsModel"), &sensors);
    engine.rootContext()->setContextProperty(QStringLiteral("visibleSensors"), &visibleSensors);
    engine.rootContext()->setContextProperty(QStringLiteral("groupedSensors"), &groupedSensors);
    engine.rootContext()->setContextProperty(QStringLiteral("monitorPrefs"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("graphPrefs"), &graphPreferences);
    engine.rootContext()->setContextProperty(QStringLiteral("publicIp"), &externalIp);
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
    window->show();
    return app.exec();
}
