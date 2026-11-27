find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

if(NOT TARGET Nebula::PluginApi)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_plugin_api"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_plugin_api"
    )
endif()

add_library(nebula_plugin_host STATIC
    include/nebula/plugin/PluginManager.h
    src/PluginManager.cpp
)
add_library(Nebula::PluginHost ALIAS nebula_plugin_host)
set_target_properties(nebula_plugin_host PROPERTIES
    EXPORT_NAME PluginHost
    POSITION_INDEPENDENT_CODE ON
)

target_compile_features(nebula_plugin_host PUBLIC cxx_std_17)
target_include_directories(nebula_plugin_host
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_plugin_host
    PUBLIC
        Nebula::PluginApi
        Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_plugin_host
    EXPORT NebulaPluginHostTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaPluginHostTargets
    FILE NebulaPluginHostTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaPluginHost
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaPluginHostConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaPluginHostConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaPluginHost
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaPluginHostConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaPluginHostConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaPluginHostConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaPluginHost
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaPluginHost
    COMPONENT NebulaSDK
)
