cmake_minimum_required(VERSION 3.22)
project(plasma-bigscreen-updater VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)
find_package(Qt6 6.6 REQUIRED COMPONENTS DBus Quick QuickControls2 Widgets)
qt_standard_project_setup()

add_executable(plasma-bigscreen-updater
    src/main.cpp
    src/updater.cpp
    src/updater.h
)
target_compile_features(plasma-bigscreen-updater PRIVATE cxx_std_17)
target_compile_definitions(plasma-bigscreen-updater PRIVATE UPDATER_VERSION="${PROJECT_VERSION}")
target_link_libraries(plasma-bigscreen-updater PRIVATE
    Qt6::DBus
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Widgets
)

qt_add_resources(plasma-bigscreen-updater updater_ui
    PREFIX "/updater"
    BASE src
    FILES src/Main.qml
)

install(TARGETS plasma-bigscreen-updater RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/io.github.vvilla_01.PlasmaBigscreenUpdater.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
