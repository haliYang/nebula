find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Sql)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Sql)
add_library(nebula_design_system STATIC
    include/nebula/design/DBConnDefine.h
    include/nebula/design/DBConnects.h
    include/nebula/design/Design.h
    src/DBConnects.cpp
    src/Design.cpp
)
add_library(Nebula::DesignSystem ALIAS nebula_design_system)
set_target_properties(nebula_design_system PROPERTIES
    EXPORT_NAME DesignSystem POSITION_INDEPENDENT_CODE ON)
target_include_directories(nebula_design_system PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nebula_design_system PUBLIC
    Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Sql)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS nebula_design_system EXPORT NebulaDesignSystemTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK)
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK)
install(EXPORT NebulaDesignSystemTargets FILE NebulaDesignSystemTargets.cmake
    NAMESPACE Nebula:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaDesignSystem
    COMPONENT NebulaSDK)
configure_package_config_file(cmake/NebulaDesignSystemConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaDesignSystemConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaDesignSystem)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaDesignSystemConfigVersion.cmake"
    VERSION 1.0.0 COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaDesignSystemConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaDesignSystemConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaDesignSystem
    COMPONENT NebulaSDK)
