find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui)

add_library(nebula_theme_pack STATIC
    include/nebula/theme/ThemePack.h
    src/ThemePack.cpp
)
add_library(Nebula::ThemePack ALIAS nebula_theme_pack)
set_target_properties(nebula_theme_pack PROPERTIES
    EXPORT_NAME ThemePack
    POSITION_INDEPENDENT_CODE ON
)
target_compile_features(nebula_theme_pack PUBLIC cxx_std_17)
target_include_directories(nebula_theme_pack
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_theme_pack
    PUBLIC Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS nebula_theme_pack
    EXPORT NebulaThemePackTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaThemePackTargets
    FILE NebulaThemePackTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaThemePack
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaThemePackConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaThemePackConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaThemePack
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaThemePackConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaThemePackConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaThemePackConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaThemePack
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaThemePack
    COMPONENT NebulaSDK
)
