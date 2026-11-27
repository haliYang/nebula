find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets)
add_library(nebula_markdown_widget_runtime STATIC
    include/nebula/markdown/MarkdownGraphicsRuntime.h
    src/MarkdownGraphicsRuntime.cpp)
add_library(Nebula::MarkdownGraphicsRuntime ALIAS nebula_markdown_widget_runtime)
set_target_properties(nebula_markdown_widget_runtime PROPERTIES
    EXPORT_NAME MarkdownGraphicsRuntime POSITION_INDEPENDENT_CODE ON)
target_include_directories(nebula_markdown_widget_runtime PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nebula_markdown_widget_runtime PUBLIC
    Nebula::MarkdownWidgetApi Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets)
