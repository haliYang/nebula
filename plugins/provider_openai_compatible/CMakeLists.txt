find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Network)

add_library(nebula_provider_openai_compatible SHARED
    OpenAiCompatibleProviderPlugin.h
    OpenAiCompatibleProviderPlugin.cpp
    provider.json
)
set_target_properties(nebula_provider_openai_compatible PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    RUNTIME_OUTPUT_DIRECTORY_DEBUG
        "${CMAKE_BINARY_DIR}/plugins/providers/openai-compatible/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE
        "${CMAKE_BINARY_DIR}/plugins/providers/openai-compatible/Release"
    LIBRARY_OUTPUT_DIRECTORY_DEBUG
        "${CMAKE_BINARY_DIR}/plugins/providers/openai-compatible/Debug"
    LIBRARY_OUTPUT_DIRECTORY_RELEASE
        "${CMAKE_BINARY_DIR}/plugins/providers/openai-compatible/Release"
)

target_link_libraries(nebula_provider_openai_compatible
    PRIVATE
        Nebula::PluginApi
        Nebula::ChatCore
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
)

include(GNUInstallDirs)
install(TARGETS nebula_provider_openai_compatible
    LIBRARY DESTINATION plugins/providers/openai-compatible COMPONENT NebulaPlugins
    RUNTIME DESTINATION plugins/providers/openai-compatible COMPONENT NebulaPlugins
)
install(FILES README.md provider.json
    DESTINATION plugins/providers/openai-compatible
    COMPONENT NebulaPlugins
)
