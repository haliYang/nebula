cmake_minimum_required(VERSION 3.16)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NEBULA_VERSION LIMIT_COUNT 1)
project(NebulaChat VERSION "${NEBULA_VERSION}" LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS
    Core Gui Network Concurrent Sql Svg WebChannel WebEngineWidgets Widgets
    Multimedia Qml Quick QuickControls2 QuickWidgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS
    Core Gui Network Concurrent Sql Svg WebChannel WebEngineWidgets Widgets
    Multimedia Qml Quick QuickControls2 QuickWidgets)

# Reusable modules do not depend on the desktop application. Consumers can add
# one module directory directly, while the desktop targets below compose all of
# them into the existing application.
add_subdirectory(modules)
add_subdirectory(plugins)

option(NEBULA_BUILD_EXAMPLES "Build standalone module usage examples" OFF)
if(NEBULA_BUILD_EXAMPLES)
    add_subdirectory(examples/module_consumer)
endif()

add_library(nebula_core INTERFACE)

target_link_libraries(nebula_core
    INTERFACE
        Nebula::ChatCore
        Nebula::Translation
        Nebula::Icons
        Nebula::AppSettings
        Nebula::Conversation
        Nebula::MarkdownCore
        Nebula::MarkdownRuntime
        Nebula::ProviderRuntime
        Nebula::ExtensionRuntime
        Nebula::ExtensionMarket
        Nebula::ThemePack
        Nebula::ThemeWidget
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Network
        Qt${QT_VERSION_MAJOR}::Sql
)

if(WIN32)
    target_link_libraries(nebula_core INTERFACE crypt32)
endif()

if(NOT TARGET Nebula::SettingsWidget)
    add_subdirectory(modules/nebula_settings_widget)
endif()
add_subdirectory(apps)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)
    if(TARGET nebula_docx_worker)
        add_executable(nebula_docx_export_tests
            tests/tst_docx_exporter.cpp
        )
        target_link_libraries(nebula_docx_export_tests
            PRIVATE
                Nebula::DocxExport
                Qt${QT_VERSION_MAJOR}::Test
        )
        get_filename_component(
            NEBULA_DOCX_DEV_PYTHON_HOME
            "${Python3_EXECUTABLE}" DIRECTORY)
        add_test(
            NAME nebula_docx_export_tests
            COMMAND nebula_docx_export_tests)
        set_tests_properties(nebula_docx_export_tests PROPERTIES
            ENVIRONMENT
                "NEBULA_DOCX_WORKER=$<TARGET_FILE:nebula_docx_worker>;NEBULA_DOCX_PYTHON_HOME=${NEBULA_DOCX_DEV_PYTHON_HOME};NEBULA_DOCX_APP_DIR=${CMAKE_CURRENT_SOURCE_DIR}/modules/nebula_docx_export/python"
            TIMEOUT 60
        )
    endif()
    if(TARGET Nebula::MarkdownRuntime
       AND TARGET Nebula::ThemeWidget
       AND TARGET Nebula::QmlMarkdown)
        add_executable(nebula_word_diagram_tests
            tests/tst_word_diagram_preparer.cpp
            apps/markdown_editor/export/WordDiagramPreparer.cpp
            apps/markdown_editor/export/WordDiagramPreparer.h
            apps/markdown_editor/preview/PreviewDocumentBuilder.cpp
            apps/markdown_editor/preview/PreviewDocumentBuilder.h
            apps/markdown_editor/preview/SafeMarkdownWebPage.cpp
            apps/markdown_editor/preview/SafeMarkdownWebPage.h
            third_party/web_assets.qrc
        )
        target_include_directories(nebula_word_diagram_tests PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/apps/markdown_editor"
        )
        target_link_libraries(nebula_word_diagram_tests PRIVATE
            Nebula::MarkdownRuntime
            Nebula::ThemeWidget
            Nebula::QmlMarkdown
            Qt${QT_VERSION_MAJOR}::Svg
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::WebEngineWidgets
            Qt${QT_VERSION_MAJOR}::Test
        )
        if(WIN32)
            target_link_libraries(
                nebula_word_diagram_tests PRIVATE crypt32)
        endif()
        add_test(
            NAME nebula_word_diagram_tests
            COMMAND nebula_word_diagram_tests)
        get_filename_component(
            NEBULA_TEST_QT_PREFIX
            "${Qt${QT_VERSION_MAJOR}_DIR}/../../.." ABSOLUTE)
        if(WIN32)
            set(NEBULA_TEST_WEBENGINE_PROCESS
                "${NEBULA_TEST_QT_PREFIX}/bin/QtWebEngineProcess.exe")
        else()
            set(NEBULA_TEST_WEBENGINE_PROCESS
                "${NEBULA_TEST_QT_PREFIX}/bin/QtWebEngineProcess")
        endif()
        set_tests_properties(nebula_word_diagram_tests PROPERTIES
            ENVIRONMENT
                "QTWEBENGINEPROCESS_PATH=${NEBULA_TEST_WEBENGINE_PROCESS};QTWEBENGINE_RESOURCES_PATH=${NEBULA_TEST_QT_PREFIX}/resources"
            ENVIRONMENT_MODIFICATION
                "PATH=path_list_prepend:${NEBULA_TEST_QT_PREFIX}/bin"
            TIMEOUT 90
        )
    endif()
    add_executable(nebula_sse_tests
        tests/tst_sseparser.cpp
    )
    target_link_libraries(nebula_sse_tests
        PRIVATE
            nebula_core
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(NAME nebula_sse_tests COMMAND nebula_sse_tests)

    add_executable(nebula_chat_tests
        tests/tst_chatclient.cpp
    )
    target_link_libraries(nebula_chat_tests
        PRIVATE
            nebula_core
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(NAME nebula_chat_tests COMMAND nebula_chat_tests)

    add_executable(nebula_translation_tests
        tests/tst_selection_translation.cpp
    )
    target_link_libraries(nebula_translation_tests
        PRIVATE
            Nebula::Translation
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_translation_tests
        COMMAND nebula_translation_tests
    )

    add_executable(nebula_design_tests
        tests/tst_designtokens.cpp
    )
    target_link_libraries(nebula_design_tests
        PRIVATE
            nebula_core
            Qt${QT_VERSION_MAJOR}::Test
    )
    target_compile_definitions(nebula_design_tests PRIVATE
        TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    )
    add_test(NAME nebula_design_tests COMMAND nebula_design_tests)

    add_executable(nebula_markdown_tests
        tests/tst_markdownrenderer.cpp
    )
    target_link_libraries(nebula_markdown_tests
        PRIVATE
            nebula_core
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(NAME nebula_markdown_tests COMMAND nebula_markdown_tests)

    add_executable(nebula_update_tests
        tests/tst_update_service.cpp
    )
    target_include_directories(
        nebula_update_tests
        PRIVATE apps/markdown_editor
    )
    target_link_libraries(nebula_update_tests
        PRIVATE
            nebula_update_service
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_update_tests
        COMMAND nebula_update_tests
    )

    add_executable(nebula_version_manager_tests
        tests/tst_version_manager.cpp
        apps/markdown_editor/update/VersionManagerDialog.cpp
        apps/markdown_editor/update/VersionManagerDialog.h
    )
    target_include_directories(
        nebula_version_manager_tests
        PRIVATE apps/markdown_editor
    )
    target_link_libraries(nebula_version_manager_tests
        PRIVATE
            nebula_update_service
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_version_manager_tests
        COMMAND nebula_version_manager_tests
    )
    set_tests_properties(
        nebula_version_manager_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(nebula_markdown_relations_tests
        tests/tst_markdown_relations.cpp
        apps/markdown_editor/links/MarkdownRelations.cpp
        apps/markdown_editor/links/MarkdownRelations.h
    )
    target_include_directories(
        nebula_markdown_relations_tests
        PRIVATE apps/markdown_editor
    )
    target_link_libraries(nebula_markdown_relations_tests
        PRIVATE
            Nebula::RelationshipGraph
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_markdown_relations_tests
        COMMAND nebula_markdown_relations_tests
    )
    set_tests_properties(
        nebula_markdown_relations_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(nebula_relation_panel_tests
        tests/tst_relation_panel.cpp
        apps/markdown_editor/links/LinkRelationsPanel.cpp
        apps/markdown_editor/links/LinkRelationsPanel.h
        apps/markdown_editor/links/MarkdownRelations.cpp
        apps/markdown_editor/links/MarkdownRelations.h
        apps/markdown_editor/links/RelationGraphWidget.cpp
        apps/markdown_editor/links/RelationGraphWidget.h
    )
    target_include_directories(
        nebula_relation_panel_tests
        PRIVATE apps/markdown_editor
    )
    target_link_libraries(nebula_relation_panel_tests
        PRIVATE
            Nebula::Icons
            Nebula::RelationshipGraph
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_relation_panel_tests
        COMMAND nebula_relation_panel_tests
    )
    set_tests_properties(
        nebula_relation_panel_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(nebula_markdown_editor_components_tests
        tests/tst_markdown_editor_components.cpp
        apps/markdown_editor/qml.qrc
        third_party/web_assets.qrc
        apps/markdown_editor/app/SingleInstanceController.cpp
        apps/markdown_editor/app/StartupTrace.cpp
        apps/markdown_editor/ai/AiTranscriptBuilder.cpp
        apps/markdown_editor/ai/ConversationController.cpp
        apps/markdown_editor/ai/ConversationPanel.cpp
        apps/markdown_editor/ai/SharedAiConfig.cpp
        apps/markdown_editor/document/DocumentSessionStore.cpp
        apps/markdown_editor/document/DocumentDropTarget.cpp
        apps/markdown_editor/document/DocumentTabsController.cpp
        apps/markdown_editor/document/DocumentWorkspace.cpp
        apps/markdown_editor/document/DocumentTypes.cpp
        apps/markdown_editor/document/StructuredSourceFormatter.cpp
        apps/markdown_editor/editor/MarkdownEditorCommands.cpp
        apps/markdown_editor/editor/LivePreviewBridge.cpp
        apps/markdown_editor/editor/WebEngineMarkdownEditor.cpp
        apps/markdown_editor/extensions/ExtensionBridge.cpp
        apps/markdown_editor/extensions/ExtensionMarketPage.cpp
        apps/markdown_editor/extensions/WebExtensionPage.cpp
        apps/markdown_editor/graph/RelationshipGraphPageController.cpp
        apps/markdown_editor/graph/RelationshipGraphPageController.h
        apps/markdown_editor/HeadingTreeWidget.cpp
        apps/markdown_editor/MarkdownHighlighter.cpp
        apps/markdown_editor/MarkdownTextEdit.cpp
        apps/markdown_editor/StructuredDataHighlighter.cpp
        apps/markdown_editor/HtmlHighlighter.cpp
        apps/markdown_editor/notebooks/NotebookPanel.cpp
        apps/markdown_editor/notebooks/NotebookRepository.cpp
        apps/markdown_editor/notebooks/NewNoteDialog.cpp
        apps/markdown_editor/preview/OutlineParser.cpp
        apps/markdown_editor/preview/MarkdownPreviewBridge.cpp
        apps/markdown_editor/preview/MarkdownPreviewWidgets.cpp
        apps/markdown_editor/preview/PreviewCoordinator.cpp
        apps/markdown_editor/preview/PreviewDocumentBuilder.cpp
        apps/markdown_editor/preview/PreviewThemeStyle.cpp
        apps/markdown_editor/preview/PreviewWebTheme.cpp
        apps/markdown_editor/preview/SafeMarkdownWebPage.cpp
        apps/markdown_editor/preview/WebPreviewController.cpp
        apps/markdown_editor/search/SearchPanel.cpp
        apps/markdown_editor/search/SearchService.cpp
        apps/markdown_editor/translation/SelectionTranslationController.cpp
        apps/markdown_editor/ui/EditorThemeStyle.cpp
        apps/markdown_editor/ui/EditorViewActions.cpp
        apps/markdown_editor/ui/FormattingToolBar.cpp
        apps/markdown_editor/ui/ClosableListWidget.cpp
        apps/markdown_editor/ui/DockChrome.h
        apps/markdown_editor/ui/DockVisibilityAnimator.cpp
        apps/markdown_editor/ui/DockVisibilityAnimator.h
        apps/markdown_editor/webengine_suite/WebEngineSuiteLoader.cpp
    )
    target_include_directories(
        nebula_markdown_editor_components_tests
        PRIVATE apps/markdown_editor)
    target_compile_definitions(
        nebula_markdown_editor_components_tests
        PRIVATE TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    target_link_libraries(nebula_markdown_editor_components_tests
        PRIVATE
            nebula_core
            Nebula::Icons
            Nebula::QmlMarkdown
            Nebula::RelationshipGraph
            Nebula::Translation
            Nebula::ThemeWidget
            Nebula::SkillRuntime
            Nebula::ExtensionRuntime
            Nebula::ExtensionMarket
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::Concurrent
            Qt${QT_VERSION_MAJOR}::WebEngineWidgets
            Qt${QT_VERSION_MAJOR}::WebChannel
            Qt${QT_VERSION_MAJOR}::QuickWidgets
            Qt${QT_VERSION_MAJOR}::Multimedia
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_markdown_editor_components_tests
        COMMAND nebula_markdown_editor_components_tests)
    if(TARGET nebula_relationship_graph_web_plugin)
        add_dependencies(
            nebula_markdown_editor_components_tests
            nebula_relationship_graph_web_plugin)
        set_tests_properties(
            nebula_markdown_editor_components_tests PROPERTIES
            ENVIRONMENT
                "NEBULA_RELATIONSHIP_GRAPH_VIEW_PLUGIN_PATH=$<TARGET_FILE:nebula_relationship_graph_web_plugin>;NEBULA_RELATIONSHIP_GRAPH_RESOURCE_DIR=${CMAKE_SOURCE_DIR}/apps/markdown_editor/resources"
        )
    endif()
    if(TARGET nebula_webengine_suite_plugin)
        add_dependencies(
            nebula_markdown_editor_components_tests
            nebula_webengine_suite_plugin)
        set_tests_properties(
            nebula_markdown_editor_components_tests PROPERTIES
            ENVIRONMENT
                "NEBULA_RELATIONSHIP_GRAPH_VIEW_PLUGIN_PATH=$<TARGET_FILE:nebula_relationship_graph_web_plugin>;NEBULA_RELATIONSHIP_GRAPH_RESOURCE_DIR=${CMAKE_SOURCE_DIR}/apps/markdown_editor/resources;NEBULA_WEBENGINE_SUITE_PLUGIN_PATH=$<TARGET_FILE:nebula_webengine_suite_plugin>"
        )
    endif()
    # This suite creates many real WebEngine profiles and GPU contexts.
    # Running it beside another Qt GUI test is not reliable on Qt 5.15.
    set_tests_properties(
        nebula_markdown_editor_components_tests
        PROPERTIES RUN_SERIAL TRUE)

    add_executable(nebula_relationship_graph_tests
        tests/tst_relationship_graph.cpp
    )
    target_link_libraries(nebula_relationship_graph_tests
        PRIVATE
            Nebula::RelationshipGraph
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_relationship_graph_tests
        COMMAND nebula_relationship_graph_tests)

    add_executable(nebula_skill_runtime_tests
        tests/tst_skill_runtime.cpp
    )
    target_link_libraries(nebula_skill_runtime_tests
        PRIVATE
            Nebula::SkillRuntime
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_skill_runtime_tests
        COMMAND nebula_skill_runtime_tests)

    add_executable(nebula_skill_market_tests
        tests/tst_skill_market.cpp
    )
    target_link_libraries(nebula_skill_market_tests
        PRIVATE
            Nebula::SkillMarket
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_skill_market_tests
        COMMAND nebula_skill_market_tests)

    add_executable(nebula_extension_runtime_tests
        tests/tst_extension_runtime.cpp
    )
    target_link_libraries(nebula_extension_runtime_tests
        PRIVATE
            Nebula::ExtensionRuntime
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_extension_runtime_tests
        COMMAND nebula_extension_runtime_tests)

    add_executable(nebula_extension_market_tests
        tests/tst_extension_market.cpp
    )
    target_link_libraries(nebula_extension_market_tests
        PRIVATE
            Nebula::ExtensionMarket
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_extension_market_tests
        COMMAND nebula_extension_market_tests)

    add_executable(nebula_document_skill_tests
        tests/tst_document_skill.cpp
        apps/markdown_editor/ai/DocumentSkillController.cpp
        apps/markdown_editor/ai/DocumentSkillController.h
    )
    target_include_directories(nebula_document_skill_tests
        PRIVATE apps/markdown_editor)
    target_link_libraries(nebula_document_skill_tests
        PRIVATE
            Nebula::ProviderRuntime
            Nebula::SkillRuntime
            Nebula::AppSettings
            Qt${QT_VERSION_MAJOR}::Network
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(
        NAME nebula_document_skill_tests
        COMMAND nebula_document_skill_tests)

    add_executable(nebula_mock_mcp_server
        tests/mock_mcp_server.cpp
    )
    target_link_libraries(nebula_mock_mcp_server
        PRIVATE Qt${QT_VERSION_MAJOR}::Core
    )

    add_executable(nebula_mcp_runtime_tests
        tests/tst_mcp_runtime.cpp
        apps/markdown_editor/ai/McpToolBridge.cpp
        apps/markdown_editor/ai/McpToolBridge.h
    )
    target_include_directories(nebula_mcp_runtime_tests
        PRIVATE apps/markdown_editor/ai)
    target_link_libraries(nebula_mcp_runtime_tests
        PRIVATE
            Nebula::McpRuntime
            Nebula::ChatCore
            Nebula::SkillRuntime
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_dependencies(
        nebula_mcp_runtime_tests nebula_mock_mcp_server)
    add_test(
        NAME nebula_mcp_runtime_tests
        COMMAND nebula_mcp_runtime_tests)

    add_executable(nebula_icons_tests
        tests/tst_iconcatalog.cpp
    )
    target_link_libraries(nebula_icons_tests
        PRIVATE
            Nebula::Icons
            Qt${QT_VERSION_MAJOR}::Gui
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(NAME nebula_icons_tests COMMAND nebula_icons_tests)

    add_executable(nebula_theme_tests
        tests/tst_theme_manager.cpp
    )
    target_link_libraries(nebula_theme_tests
        PRIVATE
            nebula_core
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(NAME nebula_theme_tests COMMAND nebula_theme_tests)
    set_tests_properties(nebula_theme_tests PROPERTIES
        ENVIRONMENT
            "NEBULA_THEME_PACK_DIR=${CMAKE_SOURCE_DIR}/plugins/themes"
    )

    add_executable(nebula_graphics_tests
        tests/tst_graphicschat.cpp
        apps/nebula-widget/src/GraphicsChatView.cpp
        apps/nebula-widget/src/GraphicsChatView.h
        apps/nebula-widget/src/GraphicsMarkdownItem.cpp
        apps/nebula-widget/src/GraphicsMarkdownItem.h
        apps/nebula-widget/src/GraphicsMessageItem.cpp
        apps/nebula-widget/src/GraphicsMessageItem.h
        apps/nebula-widget/src/MarkdownDisplayItem.h
        apps/nebula-widget/src/PluginWebEngineMarkdownItem.cpp
        apps/nebula-widget/src/PluginWebEngineMarkdownItem.h
    )
    target_link_libraries(nebula_graphics_tests
        PRIVATE
            nebula_core
            Nebula::MarkdownGraphicsRuntime
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::Test
    )
    target_include_directories(nebula_graphics_tests PRIVATE apps/nebula-widget/src)
    add_test(NAME nebula_graphics_tests COMMAND nebula_graphics_tests)

    add_executable(nebula_settings_tests
        tests/tst_settingsdialog.cpp
        apps/markdown_editor/app/AppLanguage.cpp
        apps/markdown_editor/app/AppLanguage.h
    )
    target_include_directories(
        nebula_settings_tests PRIVATE apps/markdown_editor)
    target_compile_definitions(
        nebula_settings_tests PRIVATE
        TEST_TRANSLATIONS_DIR="${CMAKE_BINARY_DIR}/apps/markdown_editor")
    target_link_libraries(nebula_settings_tests
        PRIVATE
            nebula_core
            Nebula::SettingsWidget
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_test(NAME nebula_settings_tests COMMAND nebula_settings_tests)

    add_executable(nebula_qml_tests
        tests/tst_qmlcontroller.cpp
        apps/nebula-qml/src/QmlChatController.cpp
        apps/nebula-qml/src/QmlChatController.h
        apps/nebula-widget/src/QmlChatFeedAdapter.cpp
        apps/nebula-widget/src/QmlChatFeedAdapter.h
        apps/nebula-widget/qml.qrc
    )
    target_link_libraries(nebula_qml_tests
        PRIVATE
            nebula_core
            Nebula::QmlMarkdown
            Nebula::SettingsWidget
            Qt${QT_VERSION_MAJOR}::Quick
            Qt${QT_VERSION_MAJOR}::QuickWidgets
            Qt${QT_VERSION_MAJOR}::Widgets
            Qt${QT_VERSION_MAJOR}::Test
    )
    target_include_directories(nebula_qml_tests PRIVATE
        apps/nebula-qml/src apps/nebula-widget/src)
    target_compile_definitions(nebula_qml_tests PRIVATE
        TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    )
    add_test(NAME nebula_qml_tests COMMAND nebula_qml_tests)
    set_tests_properties(nebula_qml_tests PROPERTIES
        ENVIRONMENT
            "NEBULA_THEME_PACK_DIR=${CMAKE_SOURCE_DIR}/plugins/themes"
    )

    add_executable(nebula_plugin_tests
        tests/tst_pluginmanager.cpp
    )
    target_link_libraries(nebula_plugin_tests
        PRIVATE
            Nebula::MarkdownRuntime
            Nebula::PluginHost
            Nebula::ProviderRuntime
            Nebula::ToolHost
            Qt${QT_VERSION_MAJOR}::Network
            Qt${QT_VERSION_MAJOR}::Test
    )
    add_dependencies(
        nebula_plugin_tests
        nebula_provider_openai_compatible
        nebula_markdown_md4c_plugin
        nebula_tool_echo
    )
    add_test(
        NAME nebula_plugin_tests
        COMMAND nebula_plugin_tests
    )
    set_tests_properties(nebula_plugin_tests PROPERTIES
        ENVIRONMENT
            "NEBULA_PROVIDER_PLUGIN_PATH=$<TARGET_FILE:nebula_provider_openai_compatible>;NEBULA_MARKDOWN_PLUGIN_PATH=$<TARGET_FILE:nebula_markdown_md4c_plugin>;NEBULA_TOOL_MANIFEST_PATH=$<TARGET_FILE_DIR:nebula_tool_echo>/tool.json"
    )

endif()

set(NEBULA_APPLICATION_INSTALL_TARGETS
    nebula
    nebula_qml
    nebula_markdown_editor
)
if(TARGET nebula_updater)
    list(APPEND NEBULA_APPLICATION_INSTALL_TARGETS
        nebula_updater)
endif()
install(TARGETS ${NEBULA_APPLICATION_INSTALL_TARGETS}
    RUNTIME DESTINATION bin
)

install(FILES
    THIRD_PARTY_NOTICES.md
    modules/nebula_markdown_core/vendor/md4c/LICENSE.md
    DESTINATION licenses
)


