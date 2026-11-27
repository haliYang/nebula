find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Network)

add_library(nebula_chat_core STATIC
    include/nebula/chat/ChatClient.h
    include/nebula/chat/ChatTypes.h
    include/nebula/chat/SseParser.h
    src/ChatClient.cpp
    src/ChatTypes.cpp
    src/SseParser.cpp
)
add_library(Nebula::ChatCore ALIAS nebula_chat_core)

set_target_properties(nebula_chat_core PROPERTIES EXPORT_NAME ChatCore)
set_target_properties(nebula_chat_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(nebula_chat_core PUBLIC cxx_std_17)
target_include_directories(nebula_chat_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_chat_core
    PUBLIC
        Qt${QT_VERSION_MAJOR}::Core
        Qt${QT_VERSION_MAJOR}::Network
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_chat_core
    EXPORT NebulaChatCoreTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaChatCoreTargets
    FILE NebulaChatCoreTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaChatCore
    COMPONENT NebulaSDK
)

configure_package_config_file(
    cmake/NebulaChatCoreConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaChatCoreConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaChatCore
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaChatCoreConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaChatCoreConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaChatCoreConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaChatCore
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaChatCore
    COMPONENT NebulaSDK
)
