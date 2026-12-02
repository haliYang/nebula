find_package(QT NAMES Qt6 Qt5 REQUIRED
    COMPONENTS Core Gui Widgets WebEngineWidgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED
    COMPONENTS Core Gui Widgets WebEngineWidgets)

add_library(nebula_relationship_graph_web_plugin SHARED
    RelationshipGraphWebViewPlugin.h
    RelationshipGraphWebViewPlugin.cpp
    RelationshipGraphWebView.h
    RelationshipGraphWebView.cpp
    plugin.json
)

set_target_properties(nebula_relationship_graph_web_plugin PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    RUNTIME_OUTPUT_DIRECTORY_DEBUG
        "${CMAKE_BINARY_DIR}/plugins/relationship_graph/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE
        "${CMAKE_BINARY_DIR}/plugins/relationship_graph/Release"
)

target_link_libraries(nebula_relationship_graph_web_plugin PRIVATE
    Nebula::RelationshipGraph
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::WebEngineWidgets
)

set(NEBULA_RELATIONSHIP_GRAPH_RESOURCES
    "${CMAKE_SOURCE_DIR}/apps/markdown_editor/resources")

add_custom_command(TARGET nebula_relationship_graph_web_plugin POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:nebula_relationship_graph_web_plugin>/resources/relationship-graph"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${NEBULA_RELATIONSHIP_GRAPH_RESOURCES}/relationship-graph"
        "$<TARGET_FILE_DIR:nebula_relationship_graph_web_plugin>/resources/relationship-graph"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:nebula_relationship_graph_web_plugin>/resources/neural-dashboard"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${NEBULA_RELATIONSHIP_GRAPH_RESOURCES}/neural-dashboard"
        "$<TARGET_FILE_DIR:nebula_relationship_graph_web_plugin>/resources/neural-dashboard"
    COMMENT "Copying relationship graph web view resources"
)

include(GNUInstallDirs)
install(TARGETS nebula_relationship_graph_web_plugin
    RUNTIME DESTINATION plugins/relationship_graph COMPONENT NebulaPlugins
    LIBRARY DESTINATION plugins/relationship_graph COMPONENT NebulaPlugins)
install(FILES plugin.json
    DESTINATION plugins/relationship_graph COMPONENT NebulaPlugins)
install(DIRECTORY
    "${NEBULA_RELATIONSHIP_GRAPH_RESOURCES}/relationship-graph"
    DESTINATION plugins/relationship_graph/resources
    COMPONENT NebulaPlugins)
install(DIRECTORY
    "${NEBULA_RELATIONSHIP_GRAPH_RESOURCES}/neural-dashboard"
    DESTINATION plugins/relationship_graph/resources
    COMPONENT NebulaPlugins)
