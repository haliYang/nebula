find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)

add_executable(nebula_tool_echo main.cpp)
set_target_properties(nebula_tool_echo PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY_DEBUG
        "${CMAKE_BINARY_DIR}/plugins/tools/echo/Debug"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE
        "${CMAKE_BINARY_DIR}/plugins/tools/echo/Release"
)
target_link_libraries(nebula_tool_echo PRIVATE Qt${QT_VERSION_MAJOR}::Core)

configure_file(tool.json "${CMAKE_CURRENT_BINARY_DIR}/tool.json" COPYONLY)
add_custom_command(TARGET nebula_tool_echo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/tool.json"
        "$<TARGET_FILE_DIR:nebula_tool_echo>/tool.json"
)

include(GNUInstallDirs)
install(TARGETS nebula_tool_echo
    RUNTIME DESTINATION plugins/tools/echo COMPONENT NebulaPlugins
)
install(FILES tool.json README.md
    DESTINATION plugins/tools/echo
    COMPONENT NebulaPlugins
)
