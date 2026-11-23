cmake_minimum_required(VERSION 3.21)
project(SidebarDiagnosticsLinux VERSION 0.0.19 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2 Network)
qt_standard_project_setup(REQUIRES 6.5)

qt_add_executable(sidebar-diagnostics-linux
    src/main.cpp
    src/CpuTopology.h
    src/CpuTopology.cpp
    src/GpuNaming.h
    src/GpuNaming.cpp
    src/LocalSensors.h
    src/LocalSensors.cpp
    src/MonitoringPreferences.h
    src/MonitoringPreferences.cpp
    src/VisibleSensorsModel.h
    src/VisibleSensorsModel.cpp
    src/GroupedSensorsModel.h
    src/GroupedSensorsModel.cpp
    src/GraphValues.h
    src/GraphPreferences.h
    src/GraphPreferences.cpp
    src/ProcParsing.h
    src/ProcParsing.cpp
    src/ExternalIp.h
    src/ExternalIp.cpp
    src/DockController.h
    src/DockController.cpp
    src/DockGeometry.h
    src/AppearanceValues.h
    src/TypographyValues.h
)

target_link_libraries(sidebar-diagnostics-linux PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Network
)

target_include_directories(sidebar-diagnostics-linux PRIVATE src)

# Optional on WReX: without LayerShellQt the prototype still runs as a normal window.
find_package(LayerShellQt QUIET)
if(TARGET LayerShellQt::Interface)
    target_link_libraries(sidebar-diagnostics-linux PRIVATE LayerShellQt::Interface)
    target_compile_definitions(sidebar-diagnostics-linux PRIVATE SIDEBAR_HAS_LAYER_SHELL=1)
    message(STATUS "LayerShellQt found: optional Wayland docking enabled")
else()
    message(STATUS "LayerShellQt missing: windowed prototype still available")
endif()

# Keep the on-disk QML under qml/, but expose Main.qml at the module root.
set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
set_source_files_properties(qml/MonitorSettingsWindow.qml PROPERTIES QT_RESOURCE_ALIAS MonitorSettingsWindow.qml)
set_source_files_properties(qml/SectionIcon.qml PROPERTIES QT_RESOURCE_ALIAS SectionIcon.qml)
qt_add_qml_module(sidebar-diagnostics-linux
    URI SidebarDiagnosticsLinux
    VERSION 1.0
    QML_FILES qml/Main.qml qml/MonitorSettingsWindow.qml qml/SectionIcon.qml
    NO_IMPORT_SCAN
)

# Project-bundled section art. QtQuick loads SVG when available; its PNG fallback
# is generated from the same SVG, bundled with no extra runtime packages.
qt_add_resources(sidebar-diagnostics-linux "sidebar-section-icons"
    PREFIX "/sidebar"
    FILES
        icons/cpu.svg icons/ram.svg icons/gpu.svg icons/disk.svg icons/network.svg
        icons/cpu.png icons/ram.png icons/gpu.png icons/disk.png icons/network.png
)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 QUIET COMPONENTS Test)
    if(TARGET Qt6::Test)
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
    else()
        message(STATUS "Qt6::Test not installed: parser unit tests not built")
    endif()
endif()
