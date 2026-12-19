cmake_minimum_required(VERSION 3.21)
project(SidebarDiagnosticsKDE VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Network)
qt_standard_project_setup(REQUIRES 6.5)

# Qt 6.8+ QTP0004: generate the correct qmldir structure for QML modules.
# Keep supporting Qt 6.5-6.7 by checking whether the policy exists first.
# This sets the intended behaviour rather than suppressing CMake warnings.
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(sidebar-diagnostics-kde
    src/main.cpp
    src/AutostartController.h
    src/AutostartController.cpp
    src/ExternalLinks.h
    src/ExternalLinks.cpp
    src/CpuTopology.h
    src/CpuTopology.cpp
    src/GpuNaming.h
    src/GpuNaming.cpp
    src/LocalSensors.h
    src/LocalSensors.cpp
    src/DriveProbe.h
    src/DriveProbe.cpp
    src/MonitoringPreferences.h
    src/MonitoringPreferences.cpp
    src/GroupedSensorsModel.h
    src/GroupedSensorsModel.cpp
    src/GraphValues.h
    src/RateUnits.h
    src/GraphPreferences.h
    src/GraphPreferences.cpp
    src/UpdateChecker.h
    src/UpdateChecker.cpp
    src/ProcParsing.h
    src/ProcParsing.cpp
    src/BoundedReply.h
    src/ExternalIp.h
    src/ExternalIp.cpp
    src/SettingsPaths.h
    src/DockController.h
    src/DockController.cpp
    src/DockGeometry.h
    src/AppearanceValues.h
    src/TypographyValues.h
)

target_link_libraries(sidebar-diagnostics-kde PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network
)

target_include_directories(sidebar-diagnostics-kde PRIVATE src)
target_compile_definitions(sidebar-diagnostics-kde PRIVATE SIDEBAR_VERSION="${PROJECT_VERSION}")

# Enforce working KDE Wayland docking in test/release packages while allowing
# Qt-only preview builds during local engineering.
option(SIDEBAR_REQUIRE_LAYER_SHELL "Fail if LayerShellQt cannot be linked" OFF)
# Optional on WReX: without LayerShellQt the prototype still runs as a normal window.
# The audited Qt-only preview builds on older Qt, but native docking uses
# APIs unavailable in LayerShellQt 6.3.4. Require the verified 6.6.4 baseline.
find_package(LayerShellQt 6.6.4 QUIET)
if(TARGET LayerShellQt::Interface)
    target_link_libraries(sidebar-diagnostics-kde PRIVATE LayerShellQt::Interface)
    target_compile_definitions(sidebar-diagnostics-kde PRIVATE SIDEBAR_HAS_LAYER_SHELL=1)
    message(STATUS "LayerShellQt found: optional Wayland docking enabled")
else()
    if(SIDEBAR_REQUIRE_LAYER_SHELL)
        message(FATAL_ERROR "LayerShellQt 6.6.4 or newer compatible release is required for KDE release packages; refusing a broken dock build")
    endif()
    message(STATUS "Compatible LayerShellQt (6.6.4+) missing: windowed preview still available")
endif()

# Keep the on-disk QML under qml/, but expose Main.qml at the module root.
set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(qml/MonitorSettingsWindow.qml PROPERTIES QT_RESOURCE_ALIAS MonitorSettingsWindow.qml)
set_source_files_properties(qml/SectionIcon.qml PROPERTIES QT_RESOURCE_ALIAS SectionIcon.qml)
set_source_files_properties(qml/AboutIcon.qml PROPERTIES QT_RESOURCE_ALIAS AboutIcon.qml)
qt_add_qml_module(sidebar-diagnostics-kde
    URI SidebarDiagnosticsLinux
    VERSION 1.0
    QML_FILES qml/Main.qml qml/MonitorSettingsWindow.qml qml/SectionIcon.qml qml/AboutIcon.qml
    NO_CACHEGEN # Keep QML portable across compatible Qt 6 minor versions.
    NO_IMPORT_SCAN
)

# Project-bundled raster section art. Keep the SVG originals in the source
# archive; the runtime uses PNGs and Qt Quick geometry.
qt_add_resources(sidebar-diagnostics-kde "sidebar-section-icons"
    PREFIX "/sidebar"
    FILES
        icons/cpu.png icons/ram.png icons/gpu.png icons/disk.png icons/network.png
        icons/graphs.png icons/docking.png icons/appearance.png
)

# Embedded window icon for Qt. A matching freedesktop desktop entry and hicolor
# icons are staged in packaging/ and are installed user-locally only on request.
qt_add_resources(sidebar-diagnostics-kde "sidebar-app-icon"
    PREFIX "/sidebar"
    FILES
        icons/app/icon-32.png
        icons/app/icon-64.png
        icons/app/icon-128.png
        icons/app/icon-256.png
)

# Embed the packaged launcher as the exact reference for KDE-created copies.
set(sidebar_desktop_entry packaging/io.github.jpetovello.SidebarDiagnostics.desktop)
qt_add_resources(sidebar-diagnostics-kde "sidebar-desktop-entry"
    PREFIX "/sidebar"
    FILES ${sidebar_desktop_entry})

# Install only the application, its KDE launcher and hicolor icons.
# Historical WReX upgrade scripts, local configuration, and development
# archives are deliberately NOT part of the installed DEB payload.
include(GNUInstallDirs)
set(CMAKE_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
    OWNER_READ OWNER_WRITE OWNER_EXECUTE
    GROUP_READ GROUP_EXECUTE
    WORLD_READ WORLD_EXECUTE)
install(TARGETS sidebar-diagnostics-kde RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES ${sidebar_desktop_entry}
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/applications")
foreach(sidebar_icon_size IN ITEMS 16 24 32 48 64 128 256 512)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/icons/app/icon-${sidebar_icon_size}.png"
            DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/${sidebar_icon_size}x${sidebar_icon_size}/apps"
            RENAME "io.github.jpetovello.SidebarDiagnostics.png")
endforeach()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 QUIET COMPONENTS Test)
    if(TARGET Qt6::Test)
        qt_add_executable(autostart-controller-test tests/AutostartControllerTest.cpp
            src/AutostartController.h src/AutostartController.cpp)
        target_include_directories(autostart-controller-test PRIVATE src)
        target_link_libraries(autostart-controller-test PRIVATE Qt6::Core Qt6::Test)
        qt_add_resources(autostart-controller-test "autostart-test-qml"
            PREFIX "/autostart-test"
            FILES qml/MonitorSettingsWindow.qml)
        qt_add_resources(autostart-controller-test "sidebar-desktop-entry"
            PREFIX "/sidebar"
            FILES ${sidebar_desktop_entry})
        add_test(NAME autostart-controller-test COMMAND autostart-controller-test)
        set_tests_properties(autostart-controller-test PROPERTIES
            TIMEOUT 20 ENVIRONMENT "TMPDIR=${CMAKE_CURRENT_BINARY_DIR}")
        qt_add_executable(drive-probe-test tests/DriveProbeTest.cpp
            src/DriveProbe.h src/DriveProbe.cpp
            src/LocalSensors.h src/LocalSensors.cpp
            src/CpuTopology.h src/CpuTopology.cpp
            src/GpuNaming.h src/GpuNaming.cpp
            src/ProcParsing.h src/ProcParsing.cpp)
        target_include_directories(drive-probe-test PRIVATE src)
        target_compile_definitions(drive-probe-test PRIVATE SIDEBAR_DRIVE_TEST_LOCK_DIRECTORY)
        target_link_libraries(drive-probe-test PRIVATE Qt6::Core Qt6::Network Qt6::Test)
        add_test(NAME drive-probe-test COMMAND drive-probe-test)
        set_tests_properties(drive-probe-test PROPERTIES TIMEOUT 45 RESOURCE_LOCK sidebar-drive-probes)
        add_test(NAME drive-probe-app-mode COMMAND bash -c
            [=[id=$(awk '$5=="/"{id=$1} END{print id}' /proc/self/mountinfo); test -n "$id" && exec "$1" --internal-drive-probe-v2 / "$id"]=]
            _ $<TARGET_FILE:sidebar-diagnostics-kde>)
        set_tests_properties(drive-probe-app-mode PROPERTIES TIMEOUT 10 RESOURCE_LOCK sidebar-drive-probes)
        add_test(NAME drive-probe-legacy-rejected COMMAND sidebar-diagnostics-kde --internal-drive-probe)
        set_tests_properties(drive-probe-legacy-rejected PROPERTIES TIMEOUT 5 WILL_FAIL TRUE)
        qt_add_executable(sensor-parsers-test
            tests/ProcParsingTest.cpp
            src/ProcParsing.cpp
            src/ProcParsing.h
        )
        target_include_directories(sensor-parsers-test PRIVATE src)
        target_link_libraries(sensor-parsers-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME sensor-parsers-test COMMAND sensor-parsers-test)
        qt_add_executable(cpu-topology-test tests/CpuTopologyTest.cpp
            src/CpuTopology.h src/CpuTopology.cpp)
        target_include_directories(cpu-topology-test PRIVATE src)
        target_link_libraries(cpu-topology-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME cpu-topology-test COMMAND cpu-topology-test)
        qt_add_executable(gpu-naming-test
            tests/GpuNamingTest.cpp src/GpuNaming.cpp src/GpuNaming.h)
        target_include_directories(gpu-naming-test PRIVATE src)
        target_link_libraries(gpu-naming-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME gpu-naming-test COMMAND gpu-naming-test)
        qt_add_executable(dock-geometry-test tests/DockGeometryTest.cpp src/DockGeometry.h)
        target_include_directories(dock-geometry-test PRIVATE src)
        target_link_libraries(dock-geometry-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME dock-geometry-test COMMAND dock-geometry-test)
        qt_add_executable(appearance-values-test tests/AppearanceValuesTest.cpp src/AppearanceValues.h)
        target_include_directories(appearance-values-test PRIVATE src)
        target_link_libraries(appearance-values-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME appearance-values-test COMMAND appearance-values-test)
        qt_add_executable(typography-values-test tests/TypographyValuesTest.cpp src/TypographyValues.h)
        target_include_directories(typography-values-test PRIVATE src)
        target_link_libraries(typography-values-test PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
        add_test(NAME typography-values-test COMMAND typography-values-test)
        qt_add_executable(monitoring-preferences-test
            tests/MonitoringPreferencesTest.cpp
            src/MonitoringPreferences.h src/MonitoringPreferences.cpp
        )
        target_include_directories(monitoring-preferences-test PRIVATE src)
        target_link_libraries(monitoring-preferences-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME monitoring-preferences-test COMMAND monitoring-preferences-test)
        qt_add_executable(settings-paths-test tests/SettingsPathsTest.cpp src/SettingsPaths.h)
        target_include_directories(settings-paths-test PRIVATE src)
        target_link_libraries(settings-paths-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME settings-paths-test COMMAND settings-paths-test)
        qt_add_executable(grouped-sensors-test
            tests/GroupedSensorsModelTest.cpp
            src/GroupedSensorsModel.h src/GroupedSensorsModel.cpp
            src/MonitoringPreferences.h src/MonitoringPreferences.cpp
            src/GraphPreferences.h src/GraphPreferences.cpp src/GraphValues.h
        )
        target_include_directories(grouped-sensors-test PRIVATE src)
        target_link_libraries(grouped-sensors-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME grouped-sensors-test COMMAND grouped-sensors-test)
        qt_add_executable(graph-preferences-test
            tests/GraphPreferencesTest.cpp
            src/GraphPreferences.cpp src/GraphPreferences.h src/GraphValues.h)
        target_include_directories(graph-preferences-test PRIVATE src)
        target_link_libraries(graph-preferences-test PRIVATE Qt6::Core Qt6::Test)
        add_test(NAME graph-preferences-test COMMAND graph-preferences-test)
        qt_add_executable(update-checker-test
            tests/UpdateCheckerTest.cpp src/UpdateChecker.cpp src/UpdateChecker.h)
        target_include_directories(update-checker-test PRIVATE src)
        target_link_libraries(update-checker-test PRIVATE Qt6::Core Qt6::Network Qt6::Test)
        add_test(NAME update-checker-test COMMAND update-checker-test)
        qt_add_executable(network-reply-test tests/NetworkReplyTest.cpp
            src/BoundedReply.h src/ExternalIp.h src/ExternalIp.cpp)
        target_include_directories(network-reply-test PRIVATE src)
        target_link_libraries(network-reply-test PRIVATE Qt6::Core Qt6::Network Qt6::Test)
        add_test(NAME network-reply-test COMMAND network-reply-test)
        set_tests_properties(network-reply-test PROPERTIES TIMEOUT 10)
        qt_add_executable(sensor-state-test tests/SensorStateTest.cpp
            src/LocalSensors.h src/LocalSensors.cpp
            src/DriveProbe.h src/DriveProbe.cpp
            src/CpuTopology.h src/CpuTopology.cpp
            src/GpuNaming.h src/GpuNaming.cpp
            src/ProcParsing.h src/ProcParsing.cpp)
        target_include_directories(sensor-state-test PRIVATE src)
        target_link_libraries(sensor-state-test PRIVATE Qt6::Core Qt6::Network Qt6::Test)
        add_test(NAME sensor-state-test COMMAND sensor-state-test)
        set_tests_properties(sensor-state-test PROPERTIES TIMEOUT 20)
    else()
        message(STATUS "Qt6::Test not installed: parser unit tests not built")
    endif()
endif()

# Explicit opt-in for installable distribution packages. Source builds can
# still use a normal Qt preview configuration without LayerShellQt.
option(SIDEBAR_BUILD_RELEASE_PACKAGES "Enable DEB release packaging" OFF)
if(SIDEBAR_BUILD_RELEASE_PACKAGES)
    if(NOT TARGET Qt6::Test)
        message(FATAL_ERROR "Release packages require Qt6::Test and registered CTests")
    endif()
    if(NOT SIDEBAR_REQUIRE_LAYER_SHELL)
        message(FATAL_ERROR "Release packages require -DSIDEBAR_REQUIRE_LAYER_SHELL=ON")
    endif()
    install(FILES packaging/COPYRIGHT.txt
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/doc/sidebar-diagnostics-kde"
        RENAME copyright)
    install(FILES LICENSE
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/licenses/sidebar-diagnostics-kde")
    install(FILES NOTICE
        DESTINATION "${CMAKE_INSTALL_DATAROOTDIR}/doc/sidebar-diagnostics-kde")

    set(CPACK_GENERATOR "DEB")
    set(CPACK_PACKAGE_NAME "sidebar-diagnostics-kde")
    set(CPACK_PACKAGE_VENDOR "Sidebar Diagnostics for KDE Plasma")
    # Owner-approved public contact; a cache override permits later changes.
    set(SIDEBAR_MAINTAINER_EMAIL "" CACHE STRING "Override the public DEB maintainer email")
    if(NOT SIDEBAR_MAINTAINER_EMAIL)
        set(SIDEBAR_MAINTAINER_EMAIL "59028744+JPetovello@users.noreply.github.com")
    endif()
    if(NOT SIDEBAR_MAINTAINER_EMAIL MATCHES "^[^ <>@;]+@[^ <>@;]+[.][^ <>@;]+$" OR
       SIDEBAR_MAINTAINER_EMAIL MATCHES "[\t\r\n]")
        message(FATAL_ERROR "Invalid SIDEBAR_MAINTAINER_EMAIL")
    endif()
    set(CPACK_PACKAGE_CONTACT "Jeff Petovello <${SIDEBAR_MAINTAINER_EMAIL}>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Hardware-monitoring sidebar for KDE Plasma on Wayland")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_PACKAGE_CHECKSUM SHA256)
    set(CPACK_PACKAGE_LICENSE "GPL-3.0-or-later")

    # dpkg-shlibdeps discovers ELF library requirements. QML modules are
    # included separately because the imports are not present in the ELF scan.
    # Runtime dependency names validated on Ubuntu 26.04; other Debian
    # releases require their own dependency/install testing.
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${CPACK_PACKAGE_CONTACT}")
    set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "qml6-module-qtquick, qml6-module-qtquick-controls, qml6-module-qtquick-layouts, qml6-module-qtquick-dialogs, layer-shell-qt, qt6-wayland")

    include(CPack)
endif()
