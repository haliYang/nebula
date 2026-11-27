cmake_minimum_required(VERSION 3.16)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui)

set(NEBULA_ICONS_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources")
set(NEBULA_ICONS_CATALOG
    "${NEBULA_ICONS_RESOURCE_DIR}/FluentQtIcons.json")
set(NEBULA_ICONS_ALIASES
    "${NEBULA_ICONS_RESOURCE_DIR}/FluentQtIconAliases.json")
set(NEBULA_ICONS_GENERATED_DIR
    "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(NEBULA_ICONS_INDEX
    "${NEBULA_ICONS_GENERATED_DIR}/NebulaIconIndex.inc")

add_custom_command(
    OUTPUT "${NEBULA_ICONS_INDEX}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory
        "${NEBULA_ICONS_GENERATED_DIR}"
    COMMAND "${CMAKE_COMMAND}"
        "-Dcatalog=${NEBULA_ICONS_CATALOG}"
        "-Daliases=${NEBULA_ICONS_ALIASES}"
        "-Doutput=${NEBULA_ICONS_INDEX}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateIconIndex.cmake"
    DEPENDS
        "${NEBULA_ICONS_CATALOG}"
        "${NEBULA_ICONS_ALIASES}"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateIconIndex.cmake"
    VERBATIM
)

add_library(nebula_icons STATIC
    include/nebula/icons/IconCatalog.h
    src/IconCatalog.cpp
    resources/nebula_icons.qrc
    "${NEBULA_ICONS_INDEX}"
)
add_library(Nebula::Icons ALIAS nebula_icons)

set_target_properties(nebula_icons PROPERTIES
    EXPORT_NAME Icons
    POSITION_INDEPENDENT_CODE ON
    AUTORCC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
target_include_directories(nebula_icons
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        "${NEBULA_ICONS_GENERATED_DIR}"
)
target_link_libraries(nebula_icons
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_icons
    EXPORT NebulaIconsTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaIconsTargets
    FILE NebulaIconsTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaIcons
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaIconsConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaIconsConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaIcons
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaIconsConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaIconsConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaIconsConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaIcons
    COMPONENT NebulaSDK
)
install(FILES
    README.md
    LICENSE-FluentQt.txt
    LICENSE-FluentUISystemIcons.txt
    NOTICE-FluentUISystemIcons.txt
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaIcons
    COMPONENT NebulaSDK
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    include/nebula/icons/IconCatalog.h
    src/IconCatalog.cpp
    resources/nebula_icons.qrc
    cmake/GenerateIconIndex.cmake
    cmake/NebulaIconsConfig.cmake.in
    README.md
)
