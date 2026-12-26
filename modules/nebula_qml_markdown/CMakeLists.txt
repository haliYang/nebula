find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Qml Quick)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Qml Quick)
add_library(nebula_qml_markdown STATIC
    QmlMessageModel.h QmlMessageModel.cpp
    QmlMarkdownBlocks.h QmlMarkdownBlocks.cpp
    QmlMarkdownFormatter.h QmlMarkdownFormatter.cpp
    QmlNativeCharts.h QmlNativeCharts.cpp
    QmlNativeDiagrams.h QmlNativeDiagrams.cpp
    QmlNativeMath.h QmlNativeMath.cpp
    QmlSyntaxHighlighter.h QmlSyntaxHighlighter.cpp
    qml.qrc)
add_library(Nebula::QmlMarkdown ALIAS nebula_qml_markdown)
set_target_properties(nebula_qml_markdown PROPERTIES
    EXPORT_NAME QmlMarkdown
    POSITION_INDEPENDENT_CODE ON)
target_include_directories(nebula_qml_markdown PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nebula_qml_markdown PUBLIC
    Nebula::ChatCore Nebula::MarkdownCore Nebula::ThemeWidget Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Qml Qt${QT_VERSION_MAJOR}::Quick)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_qml_markdown
    EXPORT NebulaQmlMarkdownTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(FILES
    QmlMarkdownBlocks.h
    QmlMarkdownFormatter.h
    QmlNativeCharts.h
    QmlNativeDiagrams.h
    QmlNativeMath.h
    QmlMessageModel.h
    QmlSyntaxHighlighter.h
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(DIRECTORY qml/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/nebula/qml
    COMPONENT NebulaSDK
)
install(EXPORT NebulaQmlMarkdownTargets
    FILE NebulaQmlMarkdownTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaQmlMarkdown
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaQmlMarkdownConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaQmlMarkdownConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaQmlMarkdown
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaQmlMarkdownConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaQmlMarkdownConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaQmlMarkdownConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaQmlMarkdown
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaQmlMarkdown
    COMPONENT NebulaSDK
)
