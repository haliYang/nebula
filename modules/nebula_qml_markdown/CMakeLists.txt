find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Gui Qml Quick)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Gui Qml Quick)
add_library(nebula_qml_markdown STATIC
    QmlMessageModel.h QmlMessageModel.cpp
    QmlMarkdownBlocks.h QmlMarkdownBlocks.cpp qml.qrc)
add_library(Nebula::QmlMarkdown ALIAS nebula_qml_markdown)
target_include_directories(nebula_qml_markdown PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include>)
target_link_libraries(nebula_qml_markdown PUBLIC
    Nebula::ChatCore Nebula::MarkdownCore Nebula::ThemeWidget Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Qml Qt${QT_VERSION_MAJOR}::Quick)
