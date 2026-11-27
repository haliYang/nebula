find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui)

add_library(nebula_markdown_md4c_plugin SHARED
    Md4cMarkdownRendererPlugin.h
    Md4cMarkdownRendererPlugin.cpp
    plugin.json
)
set_target_properties(nebula_markdown_md4c_plugin PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    RUNTIME_OUTPUT_DIRECTORY_DEBUG
        "${CMAKE_BINARY_DIR}/plugins/renderers/markdown/md4c/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE
        "${CMAKE_BINARY_DIR}/plugins/renderers/markdown/md4c/Release"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG
        "${CMAKE_BINARY_DIR}/plugins/renderers/markdown/md4c/Debug"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE
        "${CMAKE_BINARY_DIR}/plugins/renderers/markdown/md4c/Release"
)

target_link_libraries(nebula_markdown_md4c_plugin
    PRIVATE
        Nebula::PluginApi
        Nebula::MarkdownCore
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
)

include(GNUInstallDirs)
install(TARGETS nebula_markdown_md4c_plugin
    LIBRARY DESTINATION plugins/renderers/markdown/md4c COMPONENT NebulaPlugins
    RUNTIME DESTINATION plugins/renderers/markdown/md4c COMPONENT NebulaPlugins
)
install(FILES README.md plugin.json
    DESTINATION plugins/renderers/markdown/md4c
    COMPONENT NebulaPlugins
)
