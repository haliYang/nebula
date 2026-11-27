find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets)
add_library(nebula_markdown_widget_api INTERFACE)
add_library(Nebula::MarkdownWidgetApi ALIAS nebula_markdown_widget_api)
set_target_properties(nebula_markdown_widget_api PROPERTIES EXPORT_NAME MarkdownWidgetApi)
target_include_directories(nebula_markdown_widget_api INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nebula_markdown_widget_api INTERFACE
    Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets)
include(GNUInstallDirs)
install(TARGETS nebula_markdown_widget_api EXPORT NebulaMarkdownWidgetApiTargets
    COMPONENT NebulaSDK)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK)
install(EXPORT NebulaMarkdownWidgetApiTargets FILE NebulaMarkdownWidgetApiTargets.cmake
    NAMESPACE Nebula:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMarkdownWidgetApi
    COMPONENT NebulaSDK)
