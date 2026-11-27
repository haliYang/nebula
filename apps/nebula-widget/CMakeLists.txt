if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_resources(NEBULA_WIDGET_QML_RESOURCES qml.qrc)
else()
    qt5_add_resources(NEBULA_WIDGET_QML_RESOURCES qml.qrc)
endif()

add_executable(nebula
    src/main.cpp
    src/BackgroundWidget.cpp src/BackgroundWidget.h
    src/GraphicsChatView.cpp src/GraphicsChatView.h
    src/GraphicsMarkdownItem.cpp src/GraphicsMarkdownItem.h
    src/GraphicsMessageItem.cpp src/GraphicsMessageItem.h
    src/MainWindow.cpp src/MainWindow.h
    src/MarkdownDisplayItem.h
    src/PluginWebEngineMarkdownItem.cpp src/PluginWebEngineMarkdownItem.h
    src/QmlChatFeedAdapter.cpp src/QmlChatFeedAdapter.h
    ${NEBULA_WIDGET_QML_RESOURCES})
set_target_properties(nebula PROPERTIES AUTORCC OFF)
target_include_directories(nebula PRIVATE src)
target_link_libraries(nebula PRIVATE
    nebula_core Nebula::SettingsWidget Nebula::QmlMarkdown
    Nebula::MarkdownGraphicsRuntime Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Qml Qt${QT_VERSION_MAJOR}::Quick
    Qt${QT_VERSION_MAJOR}::QuickWidgets)
target_compile_definitions(nebula PRIVATE NEBULA_VERSION="${PROJECT_VERSION}")
if(WIN32)
    target_sources(nebula PRIVATE ../shared/nebula.rc)
    set_target_properties(nebula PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(nebula PRIVATE dwmapi)
endif()
add_dependencies(nebula nebula_markdown_webengine_plugin)
