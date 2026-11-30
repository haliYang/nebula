cmake_minimum_required(VERSION 3.16)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_library(nebula_mcp_runtime STATIC
    include/nebula/mcp/McpRuntime.h
    src/McpRuntime.cpp
)
add_library(Nebula::McpRuntime ALIAS nebula_mcp_runtime)

set_target_properties(nebula_mcp_runtime PROPERTIES
    EXPORT_NAME McpRuntime
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
target_include_directories(nebula_mcp_runtime
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_mcp_runtime
    PUBLIC Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_mcp_runtime
    EXPORT NebulaMcpRuntimeTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaMcpRuntimeTargets
    FILE NebulaMcpRuntimeTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMcpRuntime
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaMcpRuntimeConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMcpRuntimeConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMcpRuntime
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMcpRuntimeConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMcpRuntimeConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMcpRuntimeConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMcpRuntime
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaMcpRuntime
    COMPONENT NebulaSDK
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    include/nebula/mcp/McpRuntime.h
    src/McpRuntime.cpp
    cmake/NebulaMcpRuntimeConfig.cmake.in
    README.md
)
