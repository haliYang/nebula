cmake_minimum_required(VERSION 3.16)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Network)

if(NOT TARGET Nebula::SkillRuntime)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_skill_runtime"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_skill_runtime"
    )
endif()

add_library(nebula_skill_market STATIC
    include/nebula/skills/SkillMarket.h
    src/SkillMarket.cpp
)
add_library(Nebula::SkillMarket ALIAS nebula_skill_market)

set_target_properties(nebula_skill_market PROPERTIES
    EXPORT_NAME SkillMarket
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)
target_include_directories(nebula_skill_market
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_skill_market
    PUBLIC
        Nebula::SkillRuntime
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_skill_market
    EXPORT NebulaSkillMarketTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaSkillMarketTargets
    FILE NebulaSkillMarketTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaSkillMarket
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaSkillMarketConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaSkillMarketConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaSkillMarket
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaSkillMarketConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaSkillMarketConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaSkillMarketConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaSkillMarket
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaSkillMarket
    COMPONENT NebulaSDK
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    include/nebula/skills/SkillMarket.h
    src/SkillMarket.cpp
    cmake/NebulaSkillMarketConfig.cmake.in
    README.md
)
