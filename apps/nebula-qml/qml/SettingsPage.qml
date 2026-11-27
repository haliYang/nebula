import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

/**
 * 嵌入主窗口的设置工作区。
 *
 * 布局与 Widget 版设置页保持一致：左侧分类导航，右侧最大 820px 的
 * 居中内容列。保存和取消通过信号交还给主窗口处理，不再创建模态弹窗。
 */
Item {
    id: root

    property var c: chatController.themeColors
    property int category: 0
    property var config: chatController.settings()
    property var providerChoices: chatController.providers()
    property string providerValue: ""
    property string endpointValue: ""
    property string modelValue: ""
    property string apiKeyValue: ""
    property bool rememberKeyValue: false
    property string systemPromptValue: ""
    property bool streamValue: true
    property string temperatureValue: "0.7"
    property string maxTokensValue: "4096"
    property string markdownValue: "md4c"

    signal closeRequested(bool saved)
    signal themeRequested(string themeId)

    function loadConfig() {
        config = chatController.settings()
        providerValue = config.provider || ""
        endpointValue = config.endpoint || ""
        modelValue = config.model || ""
        apiKeyValue = config.apiKey || ""
        rememberKeyValue = config.rememberApiKey === true
        systemPromptValue = config.systemPrompt || ""
        streamValue = config.stream !== false
        temperatureValue = String(config.temperature !== undefined
            ? config.temperature : 0.7)
        maxTokensValue = String(config.maxTokens !== undefined
            ? config.maxTokens : 4096)
        markdownValue = config.markdownRenderer || "md4c"
    }

    function saveConfig() {
        var values = {
            "provider": providerValue,
            "endpoint": endpointValue,
            "model": modelValue,
            "apiKey": apiKeyValue,
            "rememberApiKey": rememberKeyValue,
            "systemPrompt": systemPromptValue,
            "stream": streamValue,
            "temperature": Number(temperatureValue),
            "maxTokens": Number(maxTokensValue),
            "markdownRenderer": markdownValue
        }
        if (chatController.applySettings(values))
            closeRequested(true)
    }

    Component.onCompleted: loadConfig()

    Rectangle {
        anchors.fill: parent
        color: root.c.appBackground
    }

    Rectangle {
        id: navigation
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 258
        color: root.c.appSidebar
        border.color: root.c.appBorder
        border.width: 1

        Column {
            anchors.fill: parent
            anchors.topMargin: 22
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 5

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 8
                text: "设置"
                color: root.c.appText
                font.family: chatController.sansFamily
                font.pixelSize: 18
                font.bold: true
            }
            Item { width: 1; height: 12 }

            Repeater {
                model: ["连接与模型", "对话行为", "Markdown 渲染", "外观与背景"]
                delegate: Rectangle {
                    width: navigation.width - 32
                    height: 40
                    radius: 8
                    color: root.category === index
                        ? root.c.appSelected : "transparent"
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData
                        color: root.c.appText
                        font.family: chatController.sansFamily
                        font.pixelSize: 13
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.category = index
                    }
                }
            }
        }
    }

    Rectangle {
        id: contentSurface
        anchors.left: navigation.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        color: root.c.appBackground

        Flickable {
            id: settingsScroll
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: footer.top
            clip: true
            contentWidth: width
            contentHeight: pageContent.height + 58
            boundsBehavior: Flickable.StopAtBounds

            Item {
                x: Math.max(28, (settingsScroll.width - pageWidth) / 2)
                width: Math.min(820, settingsScroll.width - 56)
                height: pageContent.height + 58
                property real pageWidth: width

                Column {
                    id: pageContent
                    width: parent.width
                    y: 30
                    spacing: 16

                    Text {
                        text: ["连接与模型", "对话行为",
                               "Markdown 渲染", "外观与背景"][root.category]
                        color: root.c.appText
                        font.family: chatController.sansFamily
                        font.pixelSize: 26
                        font.bold: true
                    }

                    Text {
                        width: parent.width
                        text: [
                            "配置 OpenAI Chat Completions 兼容服务。",
                            "定义系统提示词和请求生成参数。",
                            "选择 Markdown 的解析与排版方式。",
                            "切换内置主题，或从主界面快速预览主题效果。"
                        ][root.category]
                        color: root.c.appTextMuted
                        wrapMode: Text.Wrap
                        font.family: chatController.sansFamily
                        font.pixelSize: 13
                    }

                    // 连接与模型
                    Rectangle {
                        visible: root.category === 0
                        width: parent.width
                        height: connectionColumn.height + 34
                        radius: 10
                        color: root.c.appSurface
                        border.color: root.c.appBorder

                        Column {
                            id: connectionColumn
                            x: 16
                            y: 17
                            width: parent.width - 32
                            spacing: 13
                            Text {
                                text: "服务连接"
                                color: root.c.appText
                                font.family: chatController.sansFamily
                                font.pixelSize: 14
                                font.bold: true
                            }
                            Text {
                                text: "服务"
                                color: root.c.appTextMuted
                                font.family: chatController.sansFamily
                                font.pixelSize: 11
                            }
                            NebulaComboBox {
                                width: parent.width
                                height: 36
                                model: root.providerChoices
                                textRole: "name"
                                colors: root.c
                                currentIndex: {
                                    for (var i = 0; i < model.length; ++i) {
                                        if (model[i].id === root.providerValue)
                                            return i
                                    }
                                    return 0
                                }
                                onActivated: root.providerValue =
                                    root.providerChoices[index].id
                                onOptionActivated: root.providerValue =
                                    root.providerChoices[optionIndex].id
                            }
                            Text {
                                text: "接口地址"
                                color: root.c.appTextMuted
                                font.family: chatController.sansFamily
                                font.pixelSize: 11
                            }
                            TextField {
                                id: endpointField
                                width: parent.width
                                height: 36
                                text: root.endpointValue
                                placeholderText: "https://api.example.com/v1/chat/completions"
                                color: root.c.appText
                                placeholderTextColor: root.c.appTextFaint
                                font.family: chatController.sansFamily
                                onTextChanged: root.endpointValue = text
                                background: Rectangle {
                                    color: root.c.appInput
                                    radius: 8
                                    border.color: endpointField.activeFocus
                                        ? root.c.appAccent : root.c.appBorder
                                }
                            }
                            Text {
                                text: "模型"
                                color: root.c.appTextMuted
                                font.family: chatController.sansFamily
                                font.pixelSize: 11
                            }
                            TextField {
                                width: parent.width
                                height: 36
                                text: root.modelValue
                                placeholderText: "模型名称"
                                color: root.c.appText
                                placeholderTextColor: root.c.appTextFaint
                                font.family: chatController.sansFamily
                                onTextChanged: root.modelValue = text
                                background: Rectangle {
                                    color: root.c.appInput
                                    radius: 8
                                    border.color: parent.activeFocus
                                        ? root.c.appAccent : root.c.appBorder
                                }
                            }
                            Text {
                                text: "API Key"
                                color: root.c.appTextMuted
                                font.family: chatController.sansFamily
                                font.pixelSize: 11
                            }
                            TextField {
                                width: parent.width
                                height: 36
                                text: root.apiKeyValue
                                echoMode: TextInput.Password
                                placeholderText: "API Key"
                                color: root.c.appText
                                placeholderTextColor: root.c.appTextFaint
                                font.family: chatController.sansFamily
                                onTextChanged: root.apiKeyValue = text
                                background: Rectangle {
                                    color: root.c.appInput
                                    radius: 8
                                    border.color: parent.activeFocus
                                        ? root.c.appAccent : root.c.appBorder
                                }
                            }
                            Text {
                                text: "密钥保存"
                                color: root.c.appTextMuted
                                font.family: chatController.sansFamily
                                font.pixelSize: 11
                            }
                            CheckBox {
                                id: rememberKeyCheck
                                text: "在本机设置中保存 API Key"
                                checked: root.rememberKeyValue
                                onToggled: root.rememberKeyValue = checked
                                font.family: chatController.sansFamily
                                font.pixelSize: 12
                                palette.windowText: root.c.appTextMuted
                                indicator: Rectangle {
                                    x: 2
                                    y: (rememberKeyCheck.height - height) / 2
                                    width: 16
                                    height: 16
                                    radius: 4
                                    color: rememberKeyCheck.checked
                                        ? root.c.appText : root.c.appInput
                                    border.color: rememberKeyCheck.checked
                                        ? root.c.appText : root.c.appBorderStrong
                                    Text {
                                        anchors.centerIn: parent
                                        visible: rememberKeyCheck.checked
                                        text: "✓"
                                        color: root.c.appBackground
                                        font.pixelSize: 11
                                    }
                                }
                            }
                        }
                    }

                    // 对话行为
                    Rectangle {
                        visible: root.category === 1
                        width: parent.width
                        height: conversationColumn.height + 34
                        radius: 10
                        color: root.c.appSurface
                        border.color: root.c.appBorder

                        Column {
                            id: conversationColumn
                            x: 16
                            y: 17
                            width: parent.width - 32
                            spacing: 12
                            Text {
                                text: "系统提示词"
                                color: root.c.appText
                                font.family: chatController.sansFamily
                                font.pixelSize: 14
                                font.bold: true
                            }
                            TextArea {
                                width: parent.width
                                height: 220
                                text: root.systemPromptValue
                                wrapMode: TextArea.Wrap
                                selectByMouse: true
                                color: root.c.appText
                                font.family: chatController.sansFamily
                                font.pixelSize: 12
                                onTextChanged: root.systemPromptValue = text
                                background: Rectangle {
                                    color: root.c.appInput
                                    radius: 8
                                    border.color: parent.activeFocus
                                        ? root.c.appAccent : root.c.appBorder
                                }
                            }
                            CheckBox {
                                id: streamCheck
                                text: "使用流式输出"
                                checked: root.streamValue
                                onToggled: root.streamValue = checked
                                font.family: chatController.sansFamily
                                font.pixelSize: 12
                                indicator: Rectangle {
                                    x: 2
                                    y: (streamCheck.height - height) / 2
                                    width: 16
                                    height: 16
                                    radius: 4
                                    color: streamCheck.checked
                                        ? root.c.appText : root.c.appInput
                                    border.color: streamCheck.checked
                                        ? root.c.appText : root.c.appBorderStrong
                                    Text {
                                        anchors.centerIn: parent
                                        visible: streamCheck.checked
                                        text: "✓"
                                        color: root.c.appBackground
                                        font.pixelSize: 11
                                    }
                                }
                            }
                            Row {
                                width: parent.width
                                spacing: 12
                                TextField {
                                    width: (parent.width - 12) / 2
                                    height: 36
                                    text: root.temperatureValue
                                    placeholderText: "温度"
                                    color: root.c.appText
                                    onTextChanged: root.temperatureValue = text
                                    background: Rectangle {
                                        color: root.c.appInput
                                        radius: 8
                                        border.color: parent.activeFocus
                                            ? root.c.appAccent : root.c.appBorder
                                    }
                                }
                                TextField {
                                    width: (parent.width - 12) / 2
                                    height: 36
                                    text: root.maxTokensValue
                                    placeholderText: "最大 tokens"
                                    color: root.c.appText
                                    onTextChanged: root.maxTokensValue = text
                                    background: Rectangle {
                                        color: root.c.appInput
                                        radius: 8
                                        border.color: parent.activeFocus
                                            ? root.c.appAccent : root.c.appBorder
                                    }
                                }
                            }
                        }
                    }

                    // Markdown 渲染
                    Rectangle {
                        visible: root.category === 2
                        width: parent.width
                        height: markdownColumn.height + 34
                        radius: 10
                        color: root.c.appSurface
                        border.color: root.c.appBorder

                        Column {
                            id: markdownColumn
                            x: 16
                            y: 17
                            width: parent.width - 32
                            spacing: 12
                            Text {
                                text: "渲染后端"
                                color: root.c.appText
                                font.family: chatController.sansFamily
                                font.pixelSize: 14
                                font.bold: true
                            }
                            NebulaComboBox {
                                width: parent.width
                                height: 36
                                colors: root.c
                                model: ["md4c + QTextDocument",
                                        "Qt 原生 Markdown",
                                        "QML 原生块渲染",
                                        "Qt WebEngine"]
                                currentIndex: {
                                    return ["md4c", "qt", "qml", "webengine"]
                                        .indexOf(root.markdownValue)
                                }
                                onActivated: root.markdownValue =
                                    ["md4c", "qt", "qml", "webengine"][index]
                                onOptionActivated: root.markdownValue =
                                    ["md4c", "qt", "qml", "webengine"][optionIndex]
                            }
                            Text {
                                width: parent.width
                                text: "独立 QML 前端固定使用原生块渲染。其他方案适用于 Widget 主窗口中的混合渲染。"
                                color: root.c.appTextMuted
                                wrapMode: Text.Wrap
                                font.family: chatController.sansFamily
                                font.pixelSize: 12
                            }
                        }
                    }

                    // 外观与背景
                    Rectangle {
                        visible: root.category === 3
                        width: parent.width
                        height: appearanceColumn.height + 34
                        radius: 10
                        color: root.c.appSurface
                        border.color: root.c.appBorder

                        Column {
                            id: appearanceColumn
                            x: 16
                            y: 17
                            width: parent.width - 32
                            spacing: 12
                            Text {
                                text: "界面主题"
                                color: root.c.appText
                                font.family: chatController.sansFamily
                                font.pixelSize: 14
                                font.bold: true
                            }
                            NebulaComboBox {
                                width: parent.width
                                height: 36
                                colors: root.c
                                model: chatController.themes
                                textRole: "name"
                                currentIndex: {
                                    for (var i = 0; i < model.length; ++i) {
                                        if (model[i].id
                                            === chatController.currentThemeId)
                                            return i
                                    }
                                    return 0
                                }
                                onActivated: root.themeRequested(
                                    chatController.themes[index].id)
                                onOptionActivated: root.themeRequested(
                                    chatController.themes[optionIndex].id)
                            }
                            Text {
                                width: parent.width
                                text: "主题会立即应用。背景图和自定义颜色由共享主题包加载，并可在 Widget 版外观设置中继续编辑。"
                                color: root.c.appTextMuted
                                wrapMode: Text.Wrap
                                font.family: chatController.sansFamily
                                font.pixelSize: 12
                            }
                        }
                    }
                }
            }

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }
        }

        Rectangle {
            id: footer
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 62
            color: root.c.appBackground
            border.color: root.c.appBorder
            border.width: 1

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 30
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                Rectangle {
                    width: 78
                    height: 34
                    radius: 8
                    color: cancelHover.containsMouse
                        ? root.c.appHover : root.c.appSurface
                    border.color: root.c.appBorder
                    Text {
                        anchors.centerIn: parent
                        text: "取消"
                        color: root.c.appText
                        font.family: chatController.sansFamily
                        font.pixelSize: 12
                    }
                    MouseArea {
                        id: cancelHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.closeRequested(false)
                    }
                }
                Rectangle {
                    width: 92
                    height: 34
                    radius: 8
                    color: saveHover.containsMouse
                        ? root.c.appAccentHover : root.c.appText
                    Text {
                        anchors.centerIn: parent
                        text: "保存设置"
                        color: root.c.appBackground
                        font.family: chatController.sansFamily
                        font.pixelSize: 12
                        font.bold: true
                    }
                    MouseArea {
                        id: saveHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.saveConfig()
                    }
                }
            }
        }
    }
}
