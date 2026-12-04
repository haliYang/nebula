cmake_minimum_required(VERSION 3.16)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Network)

if(NOT TARGET Nebula::ExtensionRuntime)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_extension_runtime"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_extension_runtime"
    )
endif()

add_library(nebula_extension_market STATIC
    include/nebula/extensions/ExtensionMarket.h
    src/ExtensionMarket.cpp
)
add_library(Nebula::ExtensionMarket ALIAS nebula_extension_market)

set_target_properties(nebula_extension_market PROPERTIES
    EXPORT_NAME ExtensionMarket
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
target_include_directories(nebula_extension_market
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_extension_market
    PUBLIC
        Nebula::ExtensionRuntime
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_extension_market
    EXPORT NebulaExtensionMarketTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaExtensionMarketTargets
    FILE NebulaExtensionMarketTargets.cmake
    NAMESPACE Nebula::
    DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaExtensionMarket
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaExtensionMarketConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaExtensionMarketConfig.cmake"
    INSTALL_DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaExtensionMarket
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaExtensionMarketConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaExtensionMarketConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaExtensionMarketConfigVersion.cmake"
    DESTINATION
        ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaExtensionMarket
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION
        ${CMAKE_INSTALL_DATADIR}/doc/NebulaExtensionMarket
    COMPONENT NebulaSDK
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    include/nebula/extensions/ExtensionMarket.h
    src/ExtensionMarket.cpp
    cmake/NebulaExtensionMarketConfig.cmake.in
    README.md
)
