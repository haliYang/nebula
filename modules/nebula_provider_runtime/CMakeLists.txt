find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Network)

if(NOT TARGET Nebula::PluginHost)
    if(NOT TARGET nebula_plugin_api)
        add_subdirectory(
            "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_plugin_api"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_plugin_api"
        )
    endif()
    if(NOT TARGET nebula_plugin_host)
        add_subdirectory(
            "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_plugin_host"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_plugin_host"
        )
    endif()
endif()
if(NOT TARGET Nebula::ChatCore)
    if(NOT TARGET nebula_chat_core)
        add_subdirectory(
            "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_chat_core"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_chat_core"
        )
    endif()
endif()

add_library(nebula_provider_runtime STATIC
    include/nebula/provider/ProviderRuntime.h
    src/ProviderRuntime.cpp
)
add_library(Nebula::ProviderRuntime ALIAS nebula_provider_runtime)
set_target_properties(nebula_provider_runtime PROPERTIES
    EXPORT_NAME ProviderRuntime
    POSITION_INDEPENDENT_CODE ON
)

target_compile_features(nebula_provider_runtime PUBLIC cxx_std_17)
target_include_directories(nebula_provider_runtime
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_provider_runtime
    PUBLIC
        Nebula::ChatCore
        Nebula::PluginApi
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
    PRIVATE
        Nebula::PluginHost
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_provider_runtime
    EXPORT NebulaProviderRuntimeTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaProviderRuntimeTargets
    FILE NebulaProviderRuntimeTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaProviderRuntime
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaProviderRuntimeConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaProviderRuntimeConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaProviderRuntime
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaProviderRuntimeConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaProviderRuntimeConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaProviderRuntimeConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaProviderRuntime
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaProviderRuntime
    COMPONENT NebulaSDK
)
