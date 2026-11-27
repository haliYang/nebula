find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)
add_library(nebula_app_settings STATIC
    include/nebula/settings/AppSettings.h src/AppSettings.cpp)
add_library(Nebula::AppSettings ALIAS nebula_app_settings)
target_include_directories(nebula_app_settings PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nebula_app_settings PUBLIC
    Nebula::ChatCore Qt${QT_VERSION_MAJOR}::Core)
include(GNUInstallDirs)
install(TARGETS nebula_app_settings EXPORT NebulaAppSettingsTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK)
install(EXPORT NebulaAppSettingsTargets FILE NebulaAppSettingsTargets.cmake
    NAMESPACE Nebula:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaAppSettings
    COMPONENT NebulaSDK)
