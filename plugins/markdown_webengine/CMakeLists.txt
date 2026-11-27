find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets WebChannel WebEngineWidgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets WebChannel WebEngineWidgets)
add_library(nebula_markdown_webengine_plugin SHARED
    WebEnginePlugin.h WebEnginePlugin.cpp
    WebEngineMarkdownItem.h WebEngineMarkdownItem.cpp
    WebMarkdownBridge.h WebMarkdownBridge.cpp
    MarkdownWebDocument.h MarkdownWebDocument.cpp
    plugin.json
    "${CMAKE_SOURCE_DIR}/third_party/web_assets.qrc"
)
set_target_properties(nebula_markdown_webengine_plugin PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_BINARY_DIR}/plugins/renderers/markdown/webengine/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}/plugins/renderers/markdown/webengine/Release")
target_include_directories(nebula_markdown_webengine_plugin PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(nebula_markdown_webengine_plugin PRIVATE
    Nebula::MarkdownWidgetApi Nebula::MarkdownCore
    Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets Qt${QT_VERSION_MAJOR}::WebChannel
    Qt${QT_VERSION_MAJOR}::WebEngineWidgets)
include(GNUInstallDirs)
install(TARGETS nebula_markdown_webengine_plugin
    RUNTIME DESTINATION plugins/renderers/markdown/webengine COMPONENT NebulaPlugins
    LIBRARY DESTINATION plugins/renderers/markdown/webengine COMPONENT NebulaPlugins)
install(FILES plugin.json README.md DESTINATION plugins/renderers/markdown/webengine
    COMPONENT NebulaPlugins)
