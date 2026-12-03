cmake_minimum_required(VERSION 3.16)
file(STRINGS
    "${CMAKE_CURRENT_LIST_DIR}/../../VERSION"
    NEBULA_VERSION
    LIMIT_COUNT 1)
project(NebulaUpdater VERSION "${NEBULA_VERSION}" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_executable(nebula_updater main.cpp)
set_target_properties(nebula_updater PROPERTIES
    WIN32_EXECUTABLE TRUE
)
target_compile_definitions(
    nebula_updater
    PRIVATE NEBULA_VERSION="${PROJECT_VERSION}"
)
target_link_libraries(
    nebula_updater
    PRIVATE
        Qt${QT_VERSION_MAJOR}::Core
        user32
)

install(TARGETS nebula_updater
    RUNTIME DESTINATION bin
)
