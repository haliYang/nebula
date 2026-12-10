cmake_minimum_required(VERSION 3.16)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_library(nebula_novel_core STATIC
    include/nebula/novel/NovelProject.h
    src/NovelProject.cpp
)
add_library(Nebula::NovelCore ALIAS nebula_novel_core)

set_target_properties(nebula_novel_core PROPERTIES
    EXPORT_NAME NovelCore
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

target_include_directories(nebula_novel_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_novel_core
    PUBLIC Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_novel_core
    EXPORT NebulaNovelCoreTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaNovelCoreTargets
    FILE NebulaNovelCoreTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaNovelCore
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaNovelCoreConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaNovelCoreConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaNovelCore
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaNovelCoreConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaNovelCoreConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaNovelCoreConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaNovelCore
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaNovelCore
    COMPONENT NebulaSDK
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    include/nebula/novel/NovelProject.h
    src/NovelProject.cpp
    cmake/NebulaNovelCoreConfig.cmake.in
    README.md
)
