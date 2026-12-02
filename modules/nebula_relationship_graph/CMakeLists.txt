cmake_minimum_required(VERSION 3.16)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Widgets)

add_library(nebula_relationship_graph STATIC
    include/nebula/relationship_graph/RelationshipGraph.h
    include/nebula/relationship_graph/RelationshipGraphViewPlugin.h
    src/RelationshipGraph.cpp
    src/RelationshipGraphViewPlugin.cpp
)
add_library(Nebula::RelationshipGraph ALIAS nebula_relationship_graph)

set_target_properties(nebula_relationship_graph PROPERTIES
    EXPORT_NAME RelationshipGraph
    POSITION_INDEPENDENT_CODE ON
    AUTOMOC ON
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

target_include_directories(nebula_relationship_graph
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_relationship_graph
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_relationship_graph
    EXPORT NebulaRelationshipGraphTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaRelationshipGraphTargets
    FILE NebulaRelationshipGraphTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaRelationshipGraph
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaRelationshipGraphConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaRelationshipGraphConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaRelationshipGraph
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaRelationshipGraphConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaRelationshipGraphConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaRelationshipGraphConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaRelationshipGraph
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaRelationshipGraph
    COMPONENT NebulaSDK
)

source_group(TREE "${CMAKE_CURRENT_SOURCE_DIR}" FILES
    include/nebula/relationship_graph/RelationshipGraph.h
    include/nebula/relationship_graph/RelationshipGraphViewPlugin.h
    src/RelationshipGraph.cpp
    src/RelationshipGraphViewPlugin.cpp
    cmake/NebulaRelationshipGraphConfig.cmake.in
    README.md
)
