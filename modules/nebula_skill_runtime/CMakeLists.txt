cmake_minimum_required(VERSION 3.16)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_library(nebula_skill_runtime STATIC
    include/nebula/skills/SkillRuntime.h
    src/SkillRuntime.cpp
)
add_library(Nebula::SkillRuntime ALIAS nebula_skill_runtime)

set_target_properties(nebula_skill_runtime PROPERTIES
    EXPORT_NAME SkillRuntime
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
target_include_directories(nebula_skill_runtime
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_skill_runtime
    PUBLIC Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_skill_runtime
    EXPORT NebulaSkillRuntimeTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaSkillRuntimeTargets
    FILE NebulaSkillRuntimeTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaSkillRuntime
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaSkillRuntimeConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaSkillRuntimeConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaSkillRuntime
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaSkillRuntimeConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaSkillRuntimeConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaSkillRuntimeConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaSkillRuntime
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaSkillRuntime
    COMPONENT NebulaSDK
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    include/nebula/skills/SkillRuntime.h
    src/SkillRuntime.cpp
    cmake/NebulaSkillRuntimeConfig.cmake.in
    README.md
)
