find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Network)

add_library(nebula_translation STATIC
    include/nebula/translation/SelectionTranslator.h
    src/SelectionTranslator.cpp
)
add_library(Nebula::Translation ALIAS nebula_translation)

set_target_properties(
    nebula_translation PROPERTIES
    EXPORT_NAME Translation
    POSITION_INDEPENDENT_CODE ON
)
target_compile_features(nebula_translation PUBLIC cxx_std_17)
target_include_directories(nebula_translation
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_translation
    PUBLIC
        Nebula::ChatCore
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_translation
    EXPORT NebulaTranslationTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaTranslationTargets
    FILE NebulaTranslationTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaTranslation
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaTranslationConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaTranslationConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaTranslation
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaTranslationConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaTranslationConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaTranslationConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaTranslation
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaTranslation
    COMPONENT NebulaSDK
)
