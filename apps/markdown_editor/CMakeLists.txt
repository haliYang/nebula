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

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS
    Core Gui Widgets Network Sql Svg WebEngineWidgets Multimedia Qml Quick
    QuickControls2 QuickWidgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS
    Core Gui Widgets Network Sql Svg WebEngineWidgets Multimedia Qml Quick
    QuickControls2 QuickWidgets)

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

if(NOT TARGET Nebula::QmlMarkdown)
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

add_executable(nebula_markdown_editor
    app/SingleInstanceController.cpp
    app/SingleInstanceController.h
    main.cpp
    MarkdownEditorWindow.cpp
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
    ai/ConversationPanel.cpp
    ai/ConversationPanel.h
    ai/SharedAiConfig.cpp
    ai/SharedAiConfig.h
    document/DocumentSessionStore.cpp
    document/DocumentSessionStore.h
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
    editor/WebEngineMarkdownEditor.cpp
    editor/WebEngineMarkdownEditor.h
    export/MarkdownExportService.cpp
    export/MarkdownExportService.h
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
    preview/PreviewDocumentBuilder.cpp
    preview/PreviewDocumentBuilder.h
    preview/RelationshipGraphWebView.cpp
    preview/RelationshipGraphWebView.h
    preview/WebPreviewController.cpp
    preview/WebPreviewController.h
    ui/ClosableListWidget.cpp
    ui/ClosableListWidget.h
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
    Nebula::MarkdownRuntime
    Nebula::Conversation
    Nebula::AppSettings
    Nebula::ProviderRuntime
    Nebula::SettingsWidget
    Nebula::Icons
    Nebula::ThemeWidget
    Nebula::QmlMarkdown
    Nebula::RelationshipGraph
    Nebula::SkillRuntime
    Nebula::McpRuntime
    Nebula::SkillMarket
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Sql
    Qt${QT_VERSION_MAJOR}::Svg
    Qt${QT_VERSION_MAJOR}::WebEngineWidgets
    Qt${QT_VERSION_MAJOR}::Multimedia
    Qt${QT_VERSION_MAJOR}::Qml
    Qt${QT_VERSION_MAJOR}::Quick
    Qt${QT_VERSION_MAJOR}::QuickControls2
    Qt${QT_VERSION_MAJOR}::QuickWidgets
)

if(WIN32)
    target_link_libraries(nebula_markdown_editor PRIVATE crypt32 dwmapi)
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

source_group("Markdown Editor" FILES
    app/SingleInstanceController.cpp
    app/SingleInstanceController.h
    main.cpp
    MarkdownEditorWindow.cpp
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
    ai/ConversationPanel.cpp
    ai/ConversationPanel.h
    ai/SharedAiConfig.cpp
    ai/SharedAiConfig.h
    document/DocumentSessionStore.cpp
    document/DocumentSessionStore.h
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
    editor/WebEngineMarkdownEditor.cpp
    editor/WebEngineMarkdownEditor.h
    export/MarkdownExportService.cpp
    export/MarkdownExportService.h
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
    preview/PreviewDocumentBuilder.cpp
    preview/PreviewDocumentBuilder.h
    preview/WebPreviewController.cpp
    preview/WebPreviewController.h
    ui/ClosableListWidget.cpp
    ui/ClosableListWidget.h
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
