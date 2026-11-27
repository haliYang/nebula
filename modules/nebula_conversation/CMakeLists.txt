find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

if(NOT TARGET Nebula::ChatCore)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/../nebula_chat_core"
        "${CMAKE_CURRENT_BINARY_DIR}/nebula_chat_core"
    )
endif()

add_library(nebula_conversation STATIC
    include/nebula/conversation/Conversation.h
    include/nebula/conversation/ConversationStore.h
    src/Conversation.cpp
    src/ConversationStore.cpp
)
add_library(Nebula::Conversation ALIAS nebula_conversation)

set_target_properties(nebula_conversation PROPERTIES EXPORT_NAME Conversation)
set_target_properties(nebula_conversation PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(nebula_conversation PUBLIC cxx_std_17)
target_include_directories(nebula_conversation
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)
target_link_libraries(nebula_conversation
    PUBLIC
        Nebula::ChatCore
        Qt${QT_VERSION_MAJOR}::Core
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS nebula_conversation
    EXPORT NebulaConversationTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR} COMPONENT NebulaSDK
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT NebulaSDK
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    COMPONENT NebulaSDK
)
install(EXPORT NebulaConversationTargets
    FILE NebulaConversationTargets.cmake
    NAMESPACE Nebula::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaConversation
    COMPONENT NebulaSDK
)

configure_package_config_file(
    cmake/NebulaConversationConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaConversationConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaConversation
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaConversationConfigVersion.cmake"
    VERSION 1.0.0
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaConversationConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/NebulaConversationConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NebulaConversation
    COMPONENT NebulaSDK
)
install(FILES README.md
    DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/NebulaConversation
    COMPONENT NebulaSDK
)
