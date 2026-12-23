find_package(QT NAMES Qt6 Qt5 REQUIRED
    COMPONENTS Core Gui Widgets WebEngineWidgets WebChannel Qml Quick)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED
    COMPONENTS Core Gui Widgets WebEngineWidgets WebChannel Qml Quick)

add_library(nebula_webengine_suite_plugin SHARED
    WebEngineSuitePlugin.cpp
    WebEngineSuitePlugin.h
    plugin.json
    ../../apps/markdown_editor/webengine_suite/WebEngineSuiteApi.h
    ../../apps/markdown_editor/preview/WebPreviewController.cpp
    ../../apps/markdown_editor/preview/WebPreviewController.h
    ../../apps/markdown_editor/preview/MarkdownPreviewBridge.cpp
    ../../apps/markdown_editor/preview/MarkdownPreviewBridge.h
    ../../apps/markdown_editor/preview/SafeMarkdownWebPage.cpp
    ../../apps/markdown_editor/preview/SafeMarkdownWebPage.h
    ../../apps/markdown_editor/preview/PreviewDocumentBuilder.cpp
    ../../apps/markdown_editor/preview/PreviewDocumentBuilder.h
    ../../apps/markdown_editor/editor/WebEngineMarkdownEditor.cpp
    ../../apps/markdown_editor/editor/WebEngineMarkdownEditor.h
    ../../apps/markdown_editor/editor/LivePreviewBridge.cpp
    ../../apps/markdown_editor/editor/LivePreviewBridge.h
    ../../apps/markdown_editor/export/MarkdownExportService.cpp
    ../../apps/markdown_editor/export/MarkdownExportService.h
    ../../apps/markdown_editor/export/WordDiagramPreparer.cpp
    ../../apps/markdown_editor/export/WordDiagramPreparer.h
    ../../third_party/web_assets.qrc
)

set_target_properties(nebula_webengine_suite_plugin PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    RUNTIME_OUTPUT_DIRECTORY_DEBUG
        "${CMAKE_BINARY_DIR}/plugins/webengine_suite/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE
        "${CMAKE_BINARY_DIR}/plugins/webengine_suite/Release"
)

target_include_directories(nebula_webengine_suite_plugin PRIVATE
    "${CMAKE_SOURCE_DIR}/apps/markdown_editor"
)

target_link_libraries(nebula_webengine_suite_plugin PRIVATE
    Nebula::MarkdownRuntime
    Nebula::QmlMarkdown
    Nebula::ThemeWidget
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Svg
    Qt${QT_VERSION_MAJOR}::WebEngineWidgets
    Qt${QT_VERSION_MAJOR}::WebChannel
)

if(WIN32)
    target_link_libraries(
        nebula_webengine_suite_plugin PRIVATE crypt32)
endif()

include(GNUInstallDirs)
install(TARGETS nebula_webengine_suite_plugin
    RUNTIME DESTINATION plugins/webengine_suite COMPONENT NebulaPlugins
    LIBRARY DESTINATION plugins/webengine_suite COMPONENT NebulaPlugins)
install(FILES plugin.json
    DESTINATION plugins/webengine_suite COMPONENT NebulaPlugins)
