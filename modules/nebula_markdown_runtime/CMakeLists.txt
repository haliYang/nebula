find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

if(NOT TARGET Nebula::PluginApi)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_plugin_api"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_plugin_api"
    )
endif()
if(NOT TARGET Nebula::MarkdownCore)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_markdown_core"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_markdown_core"
    )
endif()

add_library(nebula_markdown_runtime STATIC
    include/nebula/markdown/MarkdownRuntime.h
    src/MarkdownRuntime.cpp
)
add_library(Nebula::MarkdownRuntime ALIAS nebula_markdown_runtime)
set_target_properties(nebula_markdown_runtime PROPERTIES
    EXPORT_NAME MarkdownRuntime
    POSITION_INDEPENDENT_CODE ON
)

target_compile_features(nebula_markdown_runtime PUBLIC cxx_std_17)
target_include_directories(nebula_markdown_runtime
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_markdown_runtime
    PUBLIC
        Nebula::MarkdownCore
        Nebula::PluginApi
        Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_markdown_runtime
    EXPORT NebulaMarkdownRuntimeTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaMarkdownRuntimeTargets
    FILE NebulaMarkdownRuntimeTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMarkdownRuntime
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaMarkdownRuntimeConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMarkdownRuntimeConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMarkdownRuntime
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMarkdownRuntimeConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMarkdownRuntimeConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMarkdownRuntimeConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMarkdownRuntime
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaMarkdownRuntime
    COMPONENT NebulaSDK
)
