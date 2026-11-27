find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui)

# The module vendors md4c as C sources. Enable C for source-tree consumers that
# declared only CXX in their top-level project.
if(NOT CMAKE_C_COMPILER_LOADED)
    enable_language(C)
endif()

# md4c is vendored with the module so copying this directory keeps the parser
# license and implementation together. Its headers remain an implementation
# detail of MarkdownCore.
add_library(nebula_md4c STATIC
    vendor/md4c/entity.c
    vendor/md4c/entity.h
    vendor/md4c/md4c.c
    vendor/md4c/md4c-html.c
    vendor/md4c/md4c.h
    vendor/md4c/md4c-html.h
)
add_library(Nebula::Md4c ALIAS nebula_md4c)
set_target_properties(nebula_md4c PROPERTIES EXPORT_NAME Md4c)
set_target_properties(nebula_md4c PROPERTIES POSITION_INDEPENDENT_CODE ON)
set_target_properties(nebula_md4c PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)
target_include_directories(nebula_md4c
    PRIVATE vendor/md4c
)

add_library(nebula_markdown_core STATIC
    include/nebula/markdown/MarkdownRenderer.h
    src/MarkdownRenderer.cpp
)
add_library(Nebula::MarkdownCore ALIAS nebula_markdown_core)

set_target_properties(nebula_markdown_core PROPERTIES EXPORT_NAME MarkdownCore)
set_target_properties(nebula_markdown_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(nebula_markdown_core PUBLIC cxx_std_17)
target_include_directories(nebula_markdown_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        vendor/md4c
)
target_link_libraries(nebula_markdown_core
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
    PRIVATE
        Nebula::Md4c
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_markdown_core nebula_md4c
    EXPORT NebulaMarkdownCoreTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaMarkdownCoreTargets
    FILE NebulaMarkdownCoreTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMarkdownCore
    COMPONENT NebulaSDK
)

configure_package_config_file(
    cmake/NebulaMarkdownCoreConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMarkdownCoreConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMarkdownCore
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMarkdownCoreConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMarkdownCoreConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaMarkdownCoreConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaMarkdownCore
    COMPONENT NebulaSDK
)
install(FILES
    README.md
    vendor/md4c/LICENSE.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaMarkdownCore
    COMPONENT NebulaSDK
)
