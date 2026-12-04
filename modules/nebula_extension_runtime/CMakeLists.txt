cmake_minimum_required(VERSION 3.16)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_library(nebula_extension_runtime STATIC
    include/nebula/extensions/ExtensionManifest.h
    include/nebula/extensions/ExtensionRuntime.h
    src/ExtensionRuntime.cpp
)
add_library(Nebula::ExtensionRuntime ALIAS nebula_extension_runtime)

set_target_properties(nebula_extension_runtime PROPERTIES
    EXPORT_NAME ExtensionRuntime
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
target_include_directories(nebula_extension_runtime
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_extension_runtime
    PUBLIC Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_extension_runtime
    EXPORT NebulaExtensionRuntimeTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaExtensionRuntimeTargets
    FILE NebulaExtensionRuntimeTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaExtensionRuntime
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaExtensionRuntimeConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaExtensionRuntimeConfig.cmake"
    INSTALL_DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaExtensionRuntime
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaExtensionRuntimeConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaExtensionRuntimeConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaExtensionRuntimeConfigVersion.cmake"
    DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaExtensionRuntime
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION
        ${CMAKE_INSTALL_DATADIR}/doc/NebulaExtensionRuntime
    COMPONENT NebulaSDK
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    include/nebula/extensions/ExtensionManifest.h
    include/nebula/extensions/ExtensionRuntime.h
    src/ExtensionRuntime.cpp
    cmake/NebulaExtensionRuntimeConfig.cmake.in
    README.md
)
