find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets Network Sql Svg)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets Network Sql Svg)
if(NOT TARGET Nebula::DesignSystem)
    add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../nebula_design_system"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_design_system")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/resources/app.qss")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/resources/app.qss" APP_QSS_TEMPLATE)
configure_file(resources/AppStyleTemplate.h.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/AppStyleTemplate.h" @ONLY)
add_library(nebula_theme_widget STATIC
    include/nebula/theme/widget/DesignThemeManager.h
    include/nebula/theme/widget/Theme.h
    src/DesignThemeManager.cpp
    src/Theme.cpp
    themes/themes.qrc
)
add_library(Nebula::ThemeWidget ALIAS nebula_theme_widget)
set_target_properties(nebula_theme_widget PROPERTIES
    EXPORT_NAME ThemeWidget POSITION_INDEPENDENT_CODE ON)
target_include_directories(nebula_theme_widget PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(nebula_theme_widget PUBLIC
    Nebula::DesignSystem Nebula::ThemePack
    Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Sql Qt${QT_VERSION_MAJOR}::Svg)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS nebula_theme_widget EXPORT NebulaThemeWidgetTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK)
install(FILES resources/app.qss DESTINATION ${CMAKE_INSTALL_DATADIR}/nebula
    COMPONENT NebulaSDK)
install(EXPORT NebulaThemeWidgetTargets FILE NebulaThemeWidgetTargets.cmake
    NAMESPACE Nebula:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaThemeWidget
    COMPONENT NebulaSDK)
configure_package_config_file(cmake/NebulaThemeWidgetConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaThemeWidgetConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaThemeWidget)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaThemeWidgetConfigVersion.cmake"
    VERSION 1.0.0 COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaThemeWidgetConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaThemeWidgetConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaThemeWidget
    COMPONENT NebulaSDK)
