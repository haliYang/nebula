find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_library(nebula_docx_export STATIC
    include/nebula/docx_export/DocxExporter.h
    src/DocxExporter.cpp
)
add_library(Nebula::DocxExport ALIAS nebula_docx_export)

set_target_properties(
    nebula_docx_export
    PROPERTIES
        EXPORT_NAME DocxExport
        POSITION_INDEPENDENT_CODE ON
        AUTOMOC ON
)
target_compile_features(nebula_docx_export PUBLIC cxx_std_17)
target_include_directories(nebula_docx_export
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_docx_export
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
)

# The GUI process never links CPython. This small executable owns the embedded
# interpreter and converts the Python return value back into plain JSON.
find_package(Python3 3.8 COMPONENTS Development.Embed QUIET)
set(NEBULA_DOCX_PYBIND11_INCLUDE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/worker/third_party/pybind11/include"
    CACHE PATH "pybind11 include directory used by the DOCX worker"
)
if(Python3_FOUND
   AND EXISTS "${Python3_INCLUDE_DIRS}/Python.h"
   AND EXISTS "${NEBULA_DOCX_PYBIND11_INCLUDE_DIR}/pybind11/embed.h")
    add_executable(nebula_docx_worker
        worker/main.cpp
        worker/third_party/pybind11/include/pybind11/embed.h
    )
    target_compile_features(nebula_docx_worker PRIVATE cxx_std_17)
    target_include_directories(nebula_docx_worker PRIVATE
        "${NEBULA_DOCX_PYBIND11_INCLUDE_DIR}"
    )
    target_link_libraries(nebula_docx_worker PRIVATE
        Python3::Python
    )
    if(WIN32 AND Python3_RUNTIME_LIBRARY_RELEASE)
        add_custom_command(TARGET nebula_docx_worker POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${Python3_RUNTIME_LIBRARY_RELEASE}"
                "$<TARGET_FILE_DIR:nebula_docx_worker>"
        )
    endif()
    if(MSVC)
        target_compile_options(nebula_docx_worker PRIVATE /utf-8)
    endif()

    install(TARGETS nebula_docx_worker
        RUNTIME DESTINATION docx-runtime COMPONENT NebulaDocxRuntime
    )
    install(DIRECTORY python/nebula_docx
        DESTINATION docx-runtime/app
        COMPONENT NebulaDocxRuntime
        PATTERN "__pycache__" EXCLUDE
        PATTERN "*.pyc" EXCLUDE
    )
else()
    message(STATUS
        "DOCX worker disabled: Python 3.8+ embedding SDK or vendored "
        "pybind11 headers were not found")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_docx_export
    EXPORT NebulaDocxExportTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaDocxExportTargets
    FILE NebulaDocxExportTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaDocxExport
    COMPONENT NebulaSDK
)
configure_package_config_file(
    cmake/NebulaDocxExportConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaDocxExportConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaDocxExport
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaDocxExportConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaDocxExportConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaDocxExportConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaDocxExport
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaDocxExport
    COMPONENT NebulaSDK
)
