cmake_minimum_required(VERSION 3.16)
project(NebulaModuleConsumer LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui)

option(NEBULA_USE_INSTALLED_PACKAGES
    "Consume installed Nebula packages instead of source directories" OFF)

set(NEBULA_MODULES_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../modules")

if(NEBULA_USE_INSTALLED_PACKAGES)
    find_package(NebulaChatCore CONFIG REQUIRED)
    find_package(NebulaMarkdownCore CONFIG REQUIRED)
    find_package(NebulaMarkdownRuntime CONFIG REQUIRED)
    find_package(NebulaConversation CONFIG REQUIRED)
    find_package(NebulaProviderRuntime CONFIG REQUIRED)
else()
    if(NOT TARGET Nebula::ChatCore)
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_chat_core"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_chat_core"
        )
    endif()
    if(NOT TARGET Nebula::MarkdownCore)
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_markdown_core"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_markdown_core"
        )
    endif()
    if(NOT TARGET Nebula::Conversation)
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_conversation"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_conversation"
        )
    endif()
    if(NOT TARGET Nebula::ProviderRuntime)
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_provider_runtime"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_provider_runtime"
        )
    endif()
    if(NOT TARGET Nebula::MarkdownRuntime)
        add_subdirectory(
            "${NEBULA_MODULES_DIR}/nebula_markdown_runtime"
            "${CMAKE_CURRENT_BINARY_DIR}/nebula_markdown_runtime"
        )
    endif()
endif()

add_executable(nebula_module_consumer main.cpp)
target_link_libraries(nebula_module_consumer PRIVATE
    Nebula::ChatCore
    Nebula::Conversation
    Nebula::MarkdownCore
    Nebula::MarkdownRuntime
    Nebula::ProviderRuntime
)
