cmake_minimum_required(VERSION 3.16)
file(STRINGS
    "${CMAKE_CURRENT_LIST_DIR}/../../VERSION"
    NEBULA_VERSION
    LIMIT_COUNT 1)
project(NebulaMarkdownEditor VERSION "${NEBULA_VERSION}" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

option(
    NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
    "Build without WebEngine and QML preview dependencies"
    OFF)

set(NEBULA_MARKDOWN_EDITOR_QT_COMPONENTS
    Core Gui Widgets Network Concurrent Sql Svg)
if(NOT NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW)
    list(APPEND NEBULA_MARKDOWN_EDITOR_QT_COMPONENTS
        Multimedia Qml Quick QuickControls2 QuickWidgets
        WebChannel WebEngineWidgets)
endif()
find_package(
    QT NAMES Qt6 Qt5 REQUIRED
    COMPONENTS ${NEBULA_MARKDOWN_EDITOR_QT_COMPONENTS} LinguistTools)
find_package(
    Qt${QT_VERSION_MAJOR} REQUIRED
    COMPONENTS ${NEBULA_MARKDOWN_EDITOR_QT_COMPONENTS} LinguistTools)

option(NEBULA_USE_INSTALLED_PACKAGES
    "Consume installed Nebula packages instead of source directories" OFF)

if(NOT TARGET Nebula::MarkdownRuntime)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaMarkdownRuntime CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_markdown_runtime"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_markdown_runtime"
        )
    endif()
endif()

if(NOT TARGET Nebula::ThemeWidget)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaThemeWidget CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        if(NOT TARGET Nebula::ThemePack)
            add_subdirectory(
                "${NEBULA_MODULES_DIR}/nebula_theme_pack"
                "${CMAKE_CURRENT_BINARY_DIR}/nebula_theme_pack"
            )
        endif()
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_theme_widget"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_theme_widget"
        )
    endif()
endif()

if(NOT TARGET Nebula::DocxExport)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaDocxExport CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_docx_export"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_docx_export"
        )
    endif()
endif()

if(NOT NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
   AND NOT TARGET Nebula::QmlMarkdown)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaQmlMarkdown CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        if(NOT TARGET Nebula::ChatCore)
            add_subdirectory(
                "${NEBULA_MODULES_DIR}/nebula_chat_core"
                "${CMAKE_CURRENT_BINARY_DIR}/nebula_chat_core"
            )
        endif()
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_qml_markdown"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_qml_markdown"
        )
    endif()
endif()

if(NOT TARGET Nebula::Icons)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaIcons CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_icons"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_icons"
        )
    endif()
endif()

if(NOT TARGET Nebula::Translation)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaTranslation CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        if(NOT TARGET Nebula::ChatCore)
            add_subdirectory(
                "${NEBULA_MODULES_DIR}/nebula_chat_core"
                "${CMAKE_CURRENT_BINARY_DIR}/nebula_chat_core"
            )
        endif()
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_translation"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_translation"
        )
    endif()
endif()

if(NOT TARGET Nebula::Conversation)
    set(NEBULA_MODULES_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
        CACHE PATH "Path to the Nebula reusable modules")
    add_subdirectory(
        "${NEBULA_MODULES_DIR}/nebula_conversation"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_conversation"
    )
endif()

if(NOT TARGET Nebula::AppSettings)
    set(NEBULA_MODULES_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
        CACHE PATH "Path to the Nebula reusable modules")
    add_subdirectory(
        "${NEBULA_MODULES_DIR}/nebula_app_settings"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_app_settings"
    )
endif()

if(NOT TARGET Nebula::ProviderRuntime)
    set(NEBULA_MODULES_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
        CACHE PATH "Path to the Nebula reusable modules")
    add_subdirectory(
        "${NEBULA_MODULES_DIR}/nebula_provider_runtime"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_provider_runtime"
    )
endif()

if(NOT TARGET Nebula::SettingsWidget)
    set(NEBULA_MODULES_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
        CACHE PATH "Path to the Nebula reusable modules")
    add_subdirectory(
        "${NEBULA_MODULES_DIR}/nebula_settings_widget"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_settings_widget"
    )
endif()

if(NOT TARGET Nebula::RelationshipGraph)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaRelationshipGraph CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        if(NOT TARGET Nebula::RelationshipGraph)
            add_subdirectory(
                "${NEBULA_MODULES_DIR}/nebula_relationship_graph"
                "${CMAKE_CURRENT_BINARY_DIR}/nebula_relationship_graph"
            )
        endif()
    endif()
endif()

if(NOT TARGET Nebula::SkillRuntime)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaSkillRuntime CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_skill_runtime"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_skill_runtime"
        )
    endif()
endif()

if(NOT TARGET Nebula::McpRuntime)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaMcpRuntime CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_mcp_runtime"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_mcp_runtime"
        )
    endif()
endif()

if(NOT TARGET Nebula::SkillMarket)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaSkillMarket CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_skill_market"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_skill_market"
        )
    endif()
endif()

if(NOT TARGET Nebula::ExtensionRuntime)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaExtensionRuntime CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_extension_runtime"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_extension_runtime"
        )
    endif()
endif()

if(NOT TARGET Nebula::ExtensionMarket)
    if(NEBULA_USE_INSTALLED_PACKAGES)
        find_package(NebulaExtensionMarket CONFIG REQUIRED)
    else()
        set(NEBULA_MODULES_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules"
            CACHE PATH "Path to the Nebula reusable modules")
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_extension_market"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_extension_market"
        )
    endif()
endif()

add_library(nebula_update_service STATIC
    update/UpdateService.cpp
    update/UpdateService.h
)
add_library(Nebula::UpdateService ALIAS nebula_update_service)
set_target_properties(
    nebula_update_service PROPERTIES
    POSITION_INDEPENDENT_CODE ON
)
target_compile_features(
    nebula_update_service PUBLIC cxx_std_17)
target_link_libraries(nebula_update_service
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
)

add_executable(nebula_markdown_editor
    app/AppLanguage.cpp
    app/AppLanguage.h
    app/SingleInstanceController.cpp
    app/SingleInstanceController.h
    app/StartupTrace.cpp
    app/StartupTrace.h
    main.cpp
    MarkdownEditorWindow.cpp
    MarkdownEditorWindow.Documents.cpp
    MarkdownEditorWindow.EditorWorkspace.cpp
    MarkdownEditorWindow.Links.cpp
    MarkdownEditorWindow.Window.cpp
    MarkdownEditorWindow.Workspace.cpp
    MarkdownEditorWindow.h
    MarkdownHighlighter.cpp
    MarkdownHighlighter.h
    StructuredDataHighlighter.cpp
    StructuredDataHighlighter.h
    HtmlHighlighter.cpp
    HtmlHighlighter.h
    HeadingTreeWidget.cpp
    HeadingTreeWidget.h
    MarkdownTextEdit.cpp
    MarkdownTextEdit.h
    ThemeBackgroundWidget.cpp
    ThemeBackgroundWidget.h
    ai/AiTranscriptBuilder.cpp
    ai/AiTranscriptBuilder.h
    ai/ConversationController.cpp
    ai/ConversationController.h
    ai/DocumentSkillController.cpp
    ai/DocumentSkillController.h
    ai/DocumentSkillPanel.cpp
    ai/DocumentSkillPanel.h
    ai/AiExtensionsPage.cpp
    ai/AiExtensionsPage.h
    ai/McpServerDialog.cpp
    ai/McpServerDialog.h
    ai/McpToolBridge.cpp
    ai/McpToolBridge.h
    ai/McpToolPermissionDialog.cpp
    ai/McpToolPermissionDialog.h
    ai/SkillMarketPage.cpp
    ai/SkillMarketPage.h
    extensions/ExtensionBridge.cpp
    extensions/ExtensionBridge.h
    extensions/ExtensionMarketPage.cpp
    extensions/ExtensionMarketPage.h
    extensions/WebExtensionPage.h
    ai/ConversationPanel.cpp
    ai/ConversationPanel.h
    ai/SharedAiConfig.cpp
    ai/SharedAiConfig.h
    update/VersionManagerDialog.cpp
    update/VersionManagerDialog.h
    settings/EditorSettingsDialog.cpp
    settings/EditorSettingsDialog.h
    document/DocumentSessionStore.cpp
    document/DocumentSessionStore.h
    document/DocumentDropTarget.cpp
    document/DocumentDropTarget.h
    document/DocumentLimits.h
    document/DocumentTabsController.cpp
    document/DocumentTabsController.h
    document/DocumentWorkspace.cpp
    document/DocumentWorkspace.h
    document/DocumentTypes.cpp
    document/DocumentTypes.h
    document/StructuredSourceFormatter.cpp
    document/StructuredSourceFormatter.h
    editor/MarkdownEditorCommands.cpp
    editor/MarkdownEditorCommands.h
    editor/LiveEditorController.cpp
    editor/LiveEditorController.h
    links/LinkRelationsPanel.cpp
    links/LinkRelationsPanel.h
    links/MarkdownRelations.cpp
    links/MarkdownRelations.h
    links/MarkdownRelationsController.cpp
    links/MarkdownRelationsController.h
    links/RelationGraphWidget.cpp
    links/RelationGraphWidget.h
    export/MarkdownExportService.h
    graph/RelationshipGraphPageController.cpp
    graph/RelationshipGraphPageController.h
    notebooks/NotebookRepository.cpp
    notebooks/NotebookRepository.h
    notebooks/NotebookPanel.cpp
    notebooks/NotebookPanel.h
    notebooks/NotebookWorkflow.cpp
    notebooks/NotebookWorkflow.h
    notebooks/NewNoteDialog.cpp
    notebooks/NewNoteDialog.h
    search/SearchPanel.cpp
    search/SearchPanel.h
    search/SearchService.cpp
    search/SearchService.h
    preview/MarkdownPreviewWidgets.cpp
    preview/MarkdownPreviewWidgets.h
    preview/OutlineParser.cpp
    preview/OutlineParser.h
    preview/PreviewCoordinator.h
    preview/PreviewDocumentBuilder.cpp
    preview/PreviewDocumentBuilder.h
    preview/PreviewThemeStyle.cpp
    preview/PreviewThemeStyle.h
    preview/PreviewWebTheme.cpp
    preview/PreviewWebTheme.h
    translation/SelectionTranslationController.cpp
    translation/SelectionTranslationController.h
    webengine_suite/WebEngineSuiteApi.h
    webengine_suite/WebEngineSuiteLoader.cpp
    webengine_suite/WebEngineSuiteLoader.h
    ui/ClosableListWidget.cpp
    ui/ClosableListWidget.h
    ui/DockChrome.h
    ui/DockVisibilityAnimator.cpp
    ui/DockVisibilityAnimator.h
    ui/EditorThemeStyle.cpp
    ui/EditorThemeStyle.h
    ui/EditorViewActions.cpp
    ui/EditorViewActions.h
    ui/FormattingToolBar.cpp
    ui/FormattingToolBar.h
    ui/WindowChrome.cpp
    ui/WindowChrome.h
    ui/WindowChromeController.cpp
    ui/WindowChromeController.h
    qml.qrc
    qml/ImageViewer.qml
    qml/MarkdownPreview.qml
    qml/VideoViewer.qml
)

set(NEBULA_MARKDOWN_EDITOR_TRANSLATIONS
    "${CMAKE_CURRENT_SOURCE_DIR}/translations/nebula_markdown_editor_en_US.ts")
if(QT_VERSION_MAJOR GREATER_EQUAL 6)
    qt6_add_translation(
        NEBULA_MARKDOWN_EDITOR_QM_FILES
        ${NEBULA_MARKDOWN_EDITOR_TRANSLATIONS})
else()
    qt5_add_translation(
        NEBULA_MARKDOWN_EDITOR_QM_FILES
        ${NEBULA_MARKDOWN_EDITOR_TRANSLATIONS})
endif()
if(NEBULA_MARKDOWN_EDITOR_QM_FILES)
    add_custom_target(
        nebula_markdown_editor_translations
        DEPENDS ${NEBULA_MARKDOWN_EDITOR_QM_FILES})
    add_dependencies(
        nebula_markdown_editor
        nebula_markdown_editor_translations)
    add_custom_command(TARGET nebula_markdown_editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/translations"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${NEBULA_MARKDOWN_EDITOR_QM_FILES}
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/translations"
        COMMENT "Bundling Markdown editor translations"
    )
endif()

if(NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW)
    target_sources(nebula_markdown_editor PRIVATE
        editor/WebEngineMarkdownEditorLite.cpp
        editor/WebEngineMarkdownEditor.h
        export/MarkdownExportServiceLite.cpp
        preview/PreviewCoordinatorLite.cpp
        preview/WebPreviewControllerLite.cpp
        preview/WebPreviewController.h
        extensions/WebExtensionPageLite.cpp
    )
    target_compile_definitions(
        nebula_markdown_editor
        PRIVATE NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW=1)
else()
    target_sources(nebula_markdown_editor PRIVATE
        export/MarkdownExportServiceHost.cpp
        export/WordDiagramPreparer.cpp
        export/WordDiagramPreparer.h
        preview/SafeMarkdownWebPage.cpp
        preview/SafeMarkdownWebPage.h
        preview/PreviewCoordinator.cpp
        extensions/WebExtensionPage.cpp
    )
endif()

if(WIN32)
    target_sources(nebula_markdown_editor PRIVATE
        resources/app_icon.rc
        resources/app.ico)
endif()

set_target_properties(nebula_markdown_editor PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)
target_compile_definitions(
    nebula_markdown_editor
    PRIVATE NEBULA_VERSION="${PROJECT_VERSION}")

target_link_libraries(nebula_markdown_editor PRIVATE
    Nebula::UpdateService
    Nebula::MarkdownRuntime
    Nebula::DocxExport
    Nebula::Conversation
    Nebula::AppSettings
    Nebula::ProviderRuntime
    Nebula::Translation
    Nebula::SettingsWidget
    Nebula::Icons
    Nebula::ThemeWidget
    Nebula::RelationshipGraph
    Nebula::SkillRuntime
    Nebula::McpRuntime
    Nebula::SkillMarket
    Nebula::ExtensionRuntime
    Nebula::ExtensionMarket
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Concurrent
    Qt${QT_VERSION_MAJOR}::Sql
    Qt${QT_VERSION_MAJOR}::Svg
)

if(NOT NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW)
    target_link_libraries(nebula_markdown_editor PRIVATE
        Nebula::QmlMarkdown
        Qt${QT_VERSION_MAJOR}::Multimedia
        Qt${QT_VERSION_MAJOR}::Qml
        Qt${QT_VERSION_MAJOR}::Quick
        Qt${QT_VERSION_MAJOR}::QuickControls2
        Qt${QT_VERSION_MAJOR}::QuickWidgets
        Qt${QT_VERSION_MAJOR}::WebChannel
        Qt${QT_VERSION_MAJOR}::WebEngineWidgets
    )
endif()

if(NOT NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
   AND TARGET nebula_webengine_suite_plugin)
    add_dependencies(
        nebula_markdown_editor
        nebula_webengine_suite_plugin)
    add_custom_command(TARGET nebula_markdown_editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/webengine_suite"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:nebula_webengine_suite_plugin>"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/webengine_suite/$<TARGET_FILE_NAME:nebula_webengine_suite_plugin>"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/webengine_suite/plugin.json"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/webengine_suite/plugin.json"
        COMMENT "Bundling the optional WebEngine suite plugin"
    )
endif()

if(WIN32)
    target_link_libraries(nebula_markdown_editor PRIVATE crypt32 dwmapi)
    if(TARGET nebula_updater)
        add_dependencies(nebula_markdown_editor nebula_updater)
        add_custom_command(
            TARGET nebula_markdown_editor POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:nebula_updater>"
                "$<TARGET_FILE_DIR:nebula_markdown_editor>/$<TARGET_FILE_NAME:nebula_updater>"
            COMMENT "Bundling the Nebula update helper"
        )
    endif()
endif()

set(NEBULA_APP_THEME_PACKS
    "${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/themes")
if(EXISTS "${NEBULA_APP_THEME_PACKS}")
    add_custom_command(TARGET nebula_markdown_editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/themes"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${NEBULA_APP_THEME_PACKS}/ember-noir"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/themes/ember-noir"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${NEBULA_APP_THEME_PACKS}/nebula-core-pack"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/themes/nebula-core-pack"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${NEBULA_APP_THEME_PACKS}/vscode-pack"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/themes/vscode-pack"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${NEBULA_APP_THEME_PACKS}/visual-studio-pack"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/themes/visual-studio-pack"
        COMMENT "Bundling Nebula theme packs"
    )
endif()

# When this application is built from the repository, bundle the optional md4c
# renderer plugin beside the executable. A standalone build still works and
# automatically falls back to the renderer built into MarkdownRuntime.
if(TARGET nebula_markdown_md4c_plugin)
    add_dependencies(nebula_markdown_editor nebula_markdown_md4c_plugin)
    add_custom_command(TARGET nebula_markdown_editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/renderers/markdown/md4c"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:nebula_markdown_md4c_plugin>"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/renderers/markdown/md4c/$<TARGET_FILE_NAME:nebula_markdown_md4c_plugin>"
        COMMENT "Bundling the optional Markdown renderer plugin"
    )
endif()

set(NEBULA_EXCALIDRAW_EXTENSION_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/extensions/nebula-excalidraw/dist")
set(NEBULA_OFFICE_EXTENSION_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/extensions/nebula-office/dist")
if(EXISTS "${NEBULA_EXCALIDRAW_EXTENSION_DIR}/manifest.json")
    add_custom_command(TARGET nebula_markdown_editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/extensions/official"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${NEBULA_EXCALIDRAW_EXTENSION_DIR}"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/extensions/official/nebula-excalidraw"
        COMMENT "Bundling the official Excalidraw extension"
    )
endif()
if(EXISTS "${NEBULA_OFFICE_EXTENSION_DIR}/manifest.json")
    add_custom_command(TARGET nebula_markdown_editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/extensions/official"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${NEBULA_OFFICE_EXTENSION_DIR}"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/extensions/official/nebula-office"
        COMMENT "Bundling the official Office Preview extension"
    )
endif()
foreach(NEBULA_OFFICIAL_EXTENSION
        nebula-mermaid
        nebula-table
        nebula-markmap
        nebula-kanban
        nebula-sqlite
        nebula-marp
        nebula-image
        nebula-calendar
        nebula-structured
        nebula-data-explorer
        nebula-git)
    set(NEBULA_OFFICIAL_EXTENSION_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/../../plugins/extensions/${NEBULA_OFFICIAL_EXTENSION}/dist")
    if(EXISTS "${NEBULA_OFFICIAL_EXTENSION_DIR}/manifest.json")
        add_custom_command(TARGET nebula_markdown_editor POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:nebula_markdown_editor>/extensions/official"
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${NEBULA_OFFICIAL_EXTENSION_DIR}"
                "$<TARGET_FILE_DIR:nebula_markdown_editor>/extensions/official/${NEBULA_OFFICIAL_EXTENSION}"
            COMMENT "Bundling the official ${NEBULA_OFFICIAL_EXTENSION} extension"
        )
    endif()
endforeach()

if(NOT NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
   AND TARGET nebula_relationship_graph_web_plugin)
    add_dependencies(
        nebula_markdown_editor
        nebula_relationship_graph_web_plugin)
    add_custom_command(TARGET nebula_markdown_editor POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/relationship_graph"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:nebula_relationship_graph_web_plugin>"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/relationship_graph/$<TARGET_FILE_NAME:nebula_relationship_graph_web_plugin>"
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/relationship_graph/resources/relationship-graph"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/relationship-graph"
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/relationship_graph/resources/relationship-graph"
        COMMAND ${CMAKE_COMMAND} -E remove_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/relationship_graph/resources/relationship-graph/media"
        COMMAND ${CMAKE_COMMAND} -E remove_directory
            "$<TARGET_FILE_DIR:nebula_markdown_editor>/plugins/relationship_graph/resources/neural-dashboard"
        COMMENT "Bundling the optional relationship graph web views plugin"
    )
endif()

source_group("Markdown Editor" FILES
    app/SingleInstanceController.cpp
    app/SingleInstanceController.h
    app/StartupTrace.cpp
    app/StartupTrace.h
    main.cpp
    MarkdownEditorWindow.cpp
    MarkdownEditorWindow.Documents.cpp
    MarkdownEditorWindow.EditorWorkspace.cpp
    MarkdownEditorWindow.Links.cpp
    MarkdownEditorWindow.Window.cpp
    MarkdownEditorWindow.Workspace.cpp
    MarkdownEditorWindow.h
    MarkdownHighlighter.cpp
    MarkdownHighlighter.h
    StructuredDataHighlighter.cpp
    StructuredDataHighlighter.h
    HtmlHighlighter.cpp
    HtmlHighlighter.h
    HeadingTreeWidget.cpp
    HeadingTreeWidget.h
    MarkdownTextEdit.cpp
    MarkdownTextEdit.h
    ThemeBackgroundWidget.cpp
    ThemeBackgroundWidget.h
    ai/AiTranscriptBuilder.cpp
    ai/AiTranscriptBuilder.h
    ai/ConversationController.cpp
    ai/ConversationController.h
    ai/DocumentSkillController.cpp
    ai/DocumentSkillController.h
    ai/DocumentSkillPanel.cpp
    ai/DocumentSkillPanel.h
    ai/AiExtensionsPage.cpp
    ai/AiExtensionsPage.h
    ai/McpServerDialog.cpp
    ai/McpServerDialog.h
    ai/McpToolBridge.cpp
    ai/McpToolBridge.h
    ai/McpToolPermissionDialog.cpp
    ai/McpToolPermissionDialog.h
    ai/SkillMarketPage.cpp
    ai/SkillMarketPage.h
    extensions/ExtensionBridge.cpp
    extensions/ExtensionBridge.h
    extensions/ExtensionMarketPage.cpp
    extensions/ExtensionMarketPage.h
    extensions/WebExtensionPage.h
    ai/ConversationPanel.cpp
    ai/ConversationPanel.h
    ai/SharedAiConfig.cpp
    ai/SharedAiConfig.h
    update/UpdateService.cpp
    update/UpdateService.h
    update/VersionManagerDialog.cpp
    update/VersionManagerDialog.h
    graph/RelationshipGraphPageController.cpp
    graph/RelationshipGraphPageController.h
    document/DocumentSessionStore.cpp
    document/DocumentSessionStore.h
    document/DocumentDropTarget.cpp
    document/DocumentDropTarget.h
    document/DocumentLimits.h
    document/DocumentTabsController.cpp
    document/DocumentTabsController.h
    document/DocumentWorkspace.cpp
    document/DocumentWorkspace.h
    document/DocumentTypes.cpp
    document/DocumentTypes.h
    document/StructuredSourceFormatter.cpp
    document/StructuredSourceFormatter.h
    editor/MarkdownEditorCommands.cpp
    editor/MarkdownEditorCommands.h
    editor/LivePreviewBridge.cpp
    editor/LivePreviewBridge.h
    links/LinkRelationsPanel.cpp
    links/LinkRelationsPanel.h
    links/MarkdownRelations.cpp
    links/MarkdownRelations.h
    links/MarkdownRelationsController.cpp
    links/MarkdownRelationsController.h
    links/RelationGraphWidget.cpp
    links/RelationGraphWidget.h
    editor/WebEngineMarkdownEditor.cpp
    editor/WebEngineMarkdownEditor.h
    editor/WebEngineMarkdownEditorLite.cpp
    export/MarkdownExportService.cpp
    export/MarkdownExportService.h
    export/MarkdownExportServiceLite.cpp
    notebooks/NotebookRepository.cpp
    notebooks/NotebookRepository.h
    notebooks/NotebookPanel.cpp
    notebooks/NotebookPanel.h
    notebooks/NotebookWorkflow.cpp
    notebooks/NotebookWorkflow.h
    notebooks/NewNoteDialog.cpp
    notebooks/NewNoteDialog.h
    preview/MarkdownPreviewBridge.cpp
    preview/MarkdownPreviewBridge.h
    preview/MarkdownPreviewWidgets.cpp
    preview/MarkdownPreviewWidgets.h
    preview/OutlineParser.cpp
    preview/OutlineParser.h
    preview/PreviewCoordinator.cpp
    preview/PreviewCoordinator.h
    preview/PreviewCoordinatorLite.cpp
    preview/PreviewDocumentBuilder.cpp
    preview/PreviewDocumentBuilder.h
    preview/PreviewThemeStyle.cpp
    preview/PreviewThemeStyle.h
    preview/PreviewWebTheme.cpp
    preview/PreviewWebTheme.h
    preview/SafeMarkdownWebPage.cpp
    preview/SafeMarkdownWebPage.h
    preview/WebPreviewController.cpp
    preview/WebPreviewController.h
    preview/WebPreviewControllerLite.cpp
    ui/ClosableListWidget.cpp
    ui/ClosableListWidget.h
    ui/DockChrome.h
    ui/DockVisibilityAnimator.cpp
    ui/DockVisibilityAnimator.h
    ui/EditorThemeStyle.cpp
    ui/EditorThemeStyle.h
    ui/EditorViewActions.cpp
    ui/EditorViewActions.h
    ui/FormattingToolBar.cpp
    ui/FormattingToolBar.h
    ui/WindowChrome.cpp
    ui/WindowChrome.h
    ui/WindowChromeController.cpp
    ui/WindowChromeController.h
    "${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/web_assets.qrc"
    qml.qrc
    qml/ImageViewer.qml
    qml/MarkdownPreview.qml
    qml/VideoViewer.qml
)
