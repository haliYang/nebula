if(QT_VERSION_MAJOR EQUAL 6)
    qt_add_resources(NEBULA_QML_RESOURCES qml.qrc)
else()
    qt5_add_resources(NEBULA_QML_RESOURCES qml.qrc)
endif()

add_executable(nebula_qml
    src/qml_main.cpp
    src/QmlChatController.cpp src/QmlChatController.h
    ${NEBULA_QML_RESOURCES})
set_target_properties(nebula_qml PROPERTIES AUTORCC OFF)
target_include_directories(nebula_qml PRIVATE src)
target_link_libraries(nebula_qml PRIVATE
    nebula_core Nebula::SettingsWidget Nebula::QmlMarkdown
    Qt${QT_VERSION_MAJOR}::Qml Qt${QT_VERSION_MAJOR}::Quick
    Qt${QT_VERSION_MAJOR}::QuickControls2 Qt${QT_VERSION_MAJOR}::Widgets)
target_compile_definitions(nebula_qml PRIVATE NEBULA_VERSION="${PROJECT_VERSION}")
set_target_properties(nebula_qml PROPERTIES OUTPUT_NAME "nebula-qml")
if(WIN32)
    target_sources(nebula_qml PRIVATE ../shared/nebula.rc)
    set_target_properties(nebula_qml PROPERTIES WIN32_EXECUTABLE TRUE)
    target_link_libraries(nebula_qml PRIVATE dwmapi)
endif()
