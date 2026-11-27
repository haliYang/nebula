find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_library(nebula_plugin_api INTERFACE)
add_library(Nebula::PluginApi ALIAS nebula_plugin_api)
set_target_properties(nebula_plugin_api PROPERTIES EXPORT_NAME PluginApi)

target_compile_features(nebula_plugin_api INTERFACE cxx_std_17)
target_include_directories(nebula_plugin_api
    INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_plugin_api
    INTERFACE
        Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_plugin_api
    EXPORT NebulaPluginApiTargets
    COMPONENT NebulaSDK
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaPluginApiTargets
    FILE NebulaPluginApiTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaPluginApi
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaPluginApiConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaPluginApiConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaPluginApi
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaPluginApiConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaPluginApiConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaPluginApiConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaPluginApi
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaPluginApi
    COMPONENT NebulaSDK
)
