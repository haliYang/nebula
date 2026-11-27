find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets)
add_library(nebula_settings_widget STATIC
    include/nebula/settings/widget/SettingsDialog.h src/SettingsDialog.cpp)
add_library(Nebula::SettingsWidget ALIAS nebula_settings_widget)
set_target_properties(nebula_settings_widget PROPERTIES
    EXPORT_NAME SettingsWidget
    POSITION_INDEPENDENT_CODE ON)
target_include_directories(nebula_settings_widget PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nebula_settings_widget PUBLIC
    Nebula::AppSettings
    Nebula::MarkdownCore
    Nebula::ThemeWidget
    Qt${QT_VERSION_MAJOR}::Widgets)
