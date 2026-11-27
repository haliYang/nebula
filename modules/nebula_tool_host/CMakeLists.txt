find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

if(NOT TARGET Nebula::PluginApi)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_plugin_api"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_plugin_api"
    )
endif()

add_library(nebula_tool_host STATIC
    include/nebula/tool/ProcessToolRuntime.h
    src/ProcessToolRuntime.cpp
)
add_library(Nebula::ToolHost ALIAS nebula_tool_host)
set_target_properties(nebula_tool_host PROPERTIES
    EXPORT_NAME ToolHost
    POSITION_INDEPENDENT_CODE ON
)

target_compile_features(nebula_tool_host PUBLIC cxx_std_17)
target_include_directories(nebula_tool_host
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_tool_host
    PUBLIC
        Nebula::PluginApi
        Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS nebula_tool_host
    EXPORT NebulaToolHostTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaToolHostTargets
    FILE NebulaToolHostTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaToolHost
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaToolHostConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaToolHostConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaToolHost
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaToolHostConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaToolHostConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaToolHostConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaToolHost
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaToolHost
    COMPONENT NebulaSDK
)
