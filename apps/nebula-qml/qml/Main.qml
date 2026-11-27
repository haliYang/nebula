import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    id: root
    visible: true
    width: 1380
    height: 880
    minimumWidth: 980
    minimumHeight: 640
    flags: Qt.Window | Qt.FramelessWindowHint
    color: root.c.appBackground
    title: "Nebula Chat · QML"

    property var c: chatController.themeColors
    property int sidebarWidth: 264
    property bool sidebarCollapsed: false
    property bool settingsOpen: false
    property int chromeHeight: 42
    property bool followOutput: true
    property bool themeTransitionRunning: false
    property string pendingThemeId
    property point themeTransitionCenter: Qt.point(width / 2, height / 2)
    readonly property real themeTransitionDiameter:
        Math.sqrt(width * width + height * height) * 2
    property var navigationHistory: []
    property int navigationCursor: -1
    property bool navigationGuard: false

    function showSettings() {
        settingsOpen = true
        settingsLoader.active = true
    }

    function closeSettings(saved) {
        settingsOpen = false
        settingsLoader.active = false
        inputArea.forceActiveFocus()
    }

    function rememberNavigation() {
        if (navigationGuard)
            return
        var index = chatController.currentConversationIndex
        if (index < 0 || !chatController.conversations[index])
            return
        var conversationId = chatController.conversations[index].id
        while (navigationHistory.length > navigationCursor + 1)
            navigationHistory.pop()
        if (navigationHistory.length === 0
            || navigationHistory[navigationHistory.length - 1]
                !== conversationId) {
            navigationHistory.push(conversationId)
            navigationCursor = navigationHistory.length - 1
        }
    }

    function navigateHistory(offset) {
        if (settingsOpen) {
            closeSettings(false)
            return
        }
        var targetCursor = navigationCursor + offset
        if (targetCursor < 0 || targetCursor >= navigationHistory.length)
            return
        var conversationId = navigationHistory[targetCursor]
        for (var i = 0; i < chatController.conversations.length; ++i) {
            if (chatController.conversations[i].id === conversationId) {
                navigationCursor = targetCursor
                navigationGuard = true
                chatController.selectConversation(i)
                navigationGuard = false
                return
            }
        }
    }

    function panelColor(baseColor, alpha) {
        return Qt.rgba(baseColor.r, baseColor.g, baseColor.b,
                       chatController.hasBackgroundImage ? alpha : 1.0)
    }

    function imageFillMode(name) {
        if (name === "contain")
            return Image.PreserveAspectFit
        if (name === "tile")
            return Image.Tile
        return Image.PreserveAspectCrop
    }

    function updateConversationContent() {
        if (root.followOutput)
            messageList.positionViewAtEnd()
    }

    function scrollConversationToEnd() {
        messageList.positionViewAtEnd()
    }

    function resumeConversationFollowing() {
        root.followOutput = true
    }

    function beginThemeTransition(themeId) {
        if (themeTransitionRunning
            || themeId === chatController.currentThemeId)
            return

        pendingThemeId = themeId
        // Qt 5 的自定义 ComboBox 不适合在信号回调中做 mapToItem。
        // 动画中心固定在左下角主题选择区域附近，既稳定又符合视觉来源。
        themeTransitionCenter = Qt.point(
            Math.max(120, sidebarWidth / 2), height - 92)
        themeTransitionRunning = true
        themeCombo.enabled = false
        snapshotCaptureTimer.restart()
    }

    function chooseThemeIndex(index) {
        if (index < 0 || !chatController.themes[index])
            return
        var themeId = chatController.themes[index].id
        if (themeId !== chatController.currentThemeId)
            beginThemeTransition(themeId)
    }

    function chooseModelIndex(index) {
        if (index < 0 || !chatController.modelChoices[index])
            return
        chatController.selectModel(chatController.modelChoices[index])
    }

    function selectThemeById(themeId) {
        var items = chatController.themes
        for (var i = 0; i < items.length; ++i) {
            if (items[i].id === themeId) {
                themeCombo.currentIndex = i
                // 走与鼠标点击选项相同的自定义选择信号。
                themeCombo.optionActivated(i)
                return
            }
        }
    }

    Timer {
        id: followDebounce
        interval: 70
        onTriggered: {
            root.updateConversationContent()
        }
    }

    Timer {
        id: resumeFollowTimer
        interval: 1400
        onTriggered: {
            root.followOutput = messageScrollBar.atEnd
            if (chatController.busy && root.followOutput)
                root.scrollConversationToEnd()
        }
    }

    Rectangle {
        id: titleChrome
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.chromeHeight
        color: root.c.appSidebar
        z: 300

        MouseArea {
            anchors.fill: parent
            onPressed: root.startSystemMove()
            onDoubleClicked: {
                if (root.visibility === Window.Maximized)
                    root.showNormal()
                else
                    root.showMaximized()
            }
        }

        Row {
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            TitleIconButton {
                iconSource: "qrc:/icons/chevron-left.svg"
                iconColor: root.c.appTextMuted
                hoverColor: root.c.appHover
                tooltip: "后退"
                enabled: root.settingsOpen || root.navigationCursor > 0
                onClicked: root.navigateHistory(-1)
            }
            TitleIconButton {
                iconSource: "qrc:/icons/chevron-right.svg"
                iconColor: root.c.appTextMuted
                hoverColor: root.c.appHover
                tooltip: "前进"
                enabled: root.navigationCursor >= 0
                    && root.navigationCursor + 1 < root.navigationHistory.length
                onClicked: root.navigateHistory(1)
            }
            TitleIconButton {
                iconSource: "qrc:/icons/panel-left.svg"
                iconColor: root.c.appTextMuted
                hoverColor: root.c.appHover
                tooltip: root.sidebarCollapsed ? "展开侧栏" : "收起侧栏"
                enabled: !root.settingsOpen
                onClicked: root.sidebarCollapsed = !root.sidebarCollapsed
            }

            Item { width: 8; height: 1 }

            Repeater {
                model: ["文件", "编辑", "视图", "帮助"]
                delegate: Rectangle {
                    width: menuText.width + 18
                    height: 30
                    radius: 7
                    color: menuHover.containsMouse
                        ? root.c.appHover : "transparent"
                    Text {
                        id: menuText
                        anchors.centerIn: parent
                        text: modelData
                        color: root.c.appTextMuted
                        font.family: chatController.sansFamily
                        font.pixelSize: 12
                    }
                    MouseArea {
                        id: menuHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (index === 0)
                                fileMenu.popup()
                            else if (index === 1)
                                editMenu.popup()
                            else if (index === 2)
                                viewMenu.popup()
                            else
                                helpMenu.popup()
                        }
                    }
                }
            }
        }

        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 0

            TitleIconButton {
                buttonWidth: 44
                buttonHeight: root.chromeHeight
                iconSource: "qrc:/icons/window-minimize.svg"
                iconColor: root.c.appTextMuted
                hoverColor: root.c.appHover
                tooltip: "最小化"
                onClicked: root.showMinimized()
            }
            TitleIconButton {
                buttonWidth: 44
                buttonHeight: root.chromeHeight
                iconSource: root.visibility === Window.Maximized
                    ? "qrc:/icons/window-restore.svg"
                    : "qrc:/icons/window-maximize.svg"
                iconColor: root.c.appTextMuted
                hoverColor: root.c.appHover
                tooltip: root.visibility === Window.Maximized ? "还原" : "最大化"
                onClicked: {
                    if (root.visibility === Window.Maximized)
                        root.showNormal()
                    else
                        root.showMaximized()
                }
            }
            TitleIconButton {
                buttonWidth: 44
                buttonHeight: root.chromeHeight
                iconSource: "qrc:/icons/window-close.svg"
                iconColor: root.c.appText
                destructive: true
                tooltip: "关闭"
                onClicked: root.close()
            }
        }

        CodexMenu {
            id: fileMenu
            colors: root.c
            MenuItem {
                text: "新建对话"
                onTriggered: chatController.newConversation()
            }
            MenuItem {
                text: "设置"
                onTriggered: root.showSettings()
            }
            MenuSeparator {}
            MenuItem {
                text: "退出"
                onTriggered: root.close()
            }
        }
        CodexMenu {
            id: editMenu
            colors: root.c
            MenuItem {
                text: "复制"
                onTriggered: {
                    if (inputArea.selectedText.length > 0)
                        chatController.copyText(inputArea.selectedText)
                }
            }
            MenuItem {
                text: "粘贴"
                onTriggered: inputArea.paste()
            }
            MenuItem {
                text: "全选"
                onTriggered: inputArea.selectAll()
            }
        }
        CodexMenu {
            id: viewMenu
            colors: root.c
            MenuItem {
                text: "显示/隐藏侧栏"
                onTriggered: root.sidebarCollapsed = !root.sidebarCollapsed
            }
            MenuItem {
                text: "全屏"
                onTriggered: {
                    if (root.visibility === Window.FullScreen)
                        root.showNormal()
                    else
                        root.showFullScreen()
                }
            }
            MenuItem {
                text: "最大化/还原"
                onTriggered: {
                    if (root.visibility === Window.Maximized)
                        root.showNormal()
                    else
                        root.showMaximized()
                }
            }
        }
        CodexMenu {
            id: helpMenu
            colors: root.c
            MenuItem {
                text: "关于 Nebula Chat"
                onTriggered: aboutDialog.open()
            }
        }
    }

    Dialog {
        id: aboutDialog
        title: "关于 Nebula Chat"
        modal: true
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        width: 360
        standardButtons: Dialog.Ok
        Label {
            text: "Nebula Chat\n基于 Qt、C++ 与插件架构的 AI 对话工作区。"
            color: root.c.appText
            wrapMode: Text.Wrap
        }
        background: Rectangle {
            color: root.c.appSurface
            border.color: root.c.appBorder
            radius: 12
        }
    }

    Loader {
        id: settingsLoader
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: titleChrome.bottom
        anchors.bottom: parent.bottom
        active: false
        z: 250
        source: "qrc:/qml/SettingsPage.qml"
        onLoaded: {
            item.closeRequested.connect(root.closeSettings)
            item.themeRequested.connect(function(themeId) {
                root.beginThemeTransition(themeId)
            })
        }
    }

    // 主题揭示需要捕获旧界面的真实渲染结果；所有应用内容放在这个 Item 中，
    // 动画遮罩与 ShaderEffectSource 留在它外层，避免把遮罩自身也截进去。
    Item {
        id: appContent
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: titleChrome.bottom
        anchors.bottom: parent.bottom

    Rectangle {
        anchors.fill: parent
        color: root.c.appBackground
    }

    Image {
        anchors.fill: parent
        source: chatController.backgroundImageSource
        fillMode: root.imageFillMode(chatController.backgroundImageFit)
        opacity: chatController.backgroundImageOpacity
        smooth: true
        cache: true
        visible: chatController.hasBackgroundImage
    }

    Rectangle {
        anchors.fill: parent
        color: root.c.appBackground
        opacity: chatController.hasBackgroundImage ? 0.08 : 0
    }

    Rectangle {
        id: sidebar
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: root.sidebarCollapsed ? 0 : root.sidebarWidth
        visible: width > 0
        clip: true
        color: root.panelColor(root.c.appSidebar, 0.94)
        border.color: root.c.appBorder
        border.width: 0

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Rectangle {
                    Layout.preferredWidth: 30
                    Layout.preferredHeight: 30
                    radius: 8
                    color: root.c.appText
                    Text {
                        anchors.centerIn: parent
                        text: "N"
                        color: root.c.appAccentText
                        font.family: chatController.sansFamily
                        font.pixelSize: 17
                        font.bold: true
                    }
                }
                Column {
                    Text {
                        text: "NEBULA"
                        color: root.c.appText
                        font.family: chatController.sansFamily
                        font.pixelSize: 15
                        font.bold: true
                    }
                    Text {
                        text: "QML WORKSPACE"
                        color: root.c.appTextFaint
                        font.pixelSize: 8
                        font.letterSpacing: 1
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 38
                radius: 10
                color: newChatHover.containsMouse
                    ? root.c.appHover : "transparent"
                border.color: root.c.appBorder
                CodexIcon {
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    iconSize: 16
                    source: "qrc:/icons/plus.svg"
                    color: root.c.appTextMuted
                }
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 36
                    anchors.verticalCenter: parent.verticalCenter
                    text: "新对话"
                    color: root.c.appTextMuted
                    font.family: chatController.sansFamily
                    font.pixelSize: 12
                }
                Text {
                    visible: false
                    anchors.left: parent.left
                    anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: "＋  新对话"
                    color: root.c.appText
                    font.family: chatController.sansFamily
                    font.pixelSize: 12
                    font.bold: false
                }
                MouseArea {
                    id: newChatHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: chatController.newConversation()
                }
            }

            Text {
                text: "最近对话"
                color: root.c.appTextFaint
                font.pixelSize: 11
                font.bold: true
            }

            ListView {
                id: conversationList
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 2
                model: chatController.conversations
                currentIndex: chatController.currentConversationIndex
                ScrollBar.vertical: ScrollBar {
                    policy: ScrollBar.AlwaysOff
                }

                delegate: Rectangle {
                    id: conversationRow
                    width: ListView.view.width
                    height: 34
                    radius: 6
                    color: modelData.active
                        ? root.c.appSelected
                        : rowHover.containsMouse
                            ? root.panelColor(root.c.appHover, 0.72)
                            : "transparent"
                    border.color: "transparent"

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 36
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.title
                        color: root.c.appText
                        elide: Text.ElideRight
                        font.family: chatController.sansFamily
                        font.pixelSize: chatController.bodyPointSize
                        font.bold: false
                    }

                    Rectangle {
                        id: deleteButton
                        width: 24
                        height: 24
                        z: 2
                        anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        visible: rowHover.containsMouse || deleteHover.containsMouse
                        radius: 5
                        color: deleteHover.containsMouse
                            ? root.c.appHover : "transparent"
                        CodexIcon {
                            anchors.centerIn: parent
                            iconSize: 11
                            source: "qrc:/icons/window-close.svg"
                            color: deleteHover.containsMouse
                                ? root.c.appText : root.c.appTextMuted
                        }
                        MouseArea {
                            id: deleteHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: chatController.deleteConversation(index)
                        }
                    }

                    MouseArea {
                        id: rowHover
                        z: 1
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: chatController.selectConversation(index)
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: root.c.appBorder
            }

            Text {
                text: "界面主题"
                color: root.c.appTextFaint
                font.pixelSize: 11
                font.bold: true
            }

            NebulaComboBox {
                id: themeCombo
                property bool selectionReady: false
                Layout.fillWidth: true
                model: chatController.themes
                textRole: "name"
                colors: root.c
                onActivated: root.chooseThemeIndex(index)
                onOptionActivated: root.chooseThemeIndex(optionIndex)
                onCurrentIndexChanged: {
                    if (selectionReady)
                        root.chooseThemeIndex(currentIndex)
                }

                function syncTheme() {
                    var items = chatController.themes
                    for (var i = 0; i < items.length; ++i) {
                        if (items[i].id === chatController.currentThemeId) {
                            currentIndex = i
                            return
                        }
                    }
                }
                Component.onCompleted: {
                    syncTheme()
                    selectionReady = true
                }
                Connections {
                    target: chatController
                    function onThemeChanged() { themeCombo.syncTheme() }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 34
                radius: 8
                color: settingsHover.containsMouse
                    ? root.c.appHover : "transparent"
                border.color: "transparent"
                CodexIcon {
                    x: 9
                    anchors.verticalCenter: parent.verticalCenter
                    iconSize: 16
                    source: "qrc:/icons/settings.svg"
                    color: root.c.appTextMuted
                }
                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 33
                    anchors.verticalCenter: parent.verticalCenter
                    text: "设置与模型"
                    color: root.c.appTextMuted
                    font.family: chatController.sansFamily
                    font.pixelSize: 12
                }
                Text {
                    visible: false
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    text: "⚙  设置与模型"
                    color: root.c.appTextMuted
                    font.pixelSize: 12
                }
                MouseArea {
                    id: settingsHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.showSettings()
                }
            }
        }
    }

    Rectangle {
        id: splitter
        x: sidebar.width
        width: sidebar.visible ? 1 : 0
        height: parent.height
        color: splitterHover.containsMouse
            ? root.c.appBorderStrong : root.c.appBorder
    }

    MouseArea {
        id: splitterHover
        x: sidebar.width - 3
        width: 11
        height: parent.height
        hoverEnabled: true
        cursorShape: Qt.SplitHCursor
        visible: !root.sidebarCollapsed
        property real pressX: 0
        property int startWidth: 0
        onPressed: {
            pressX = mouse.x
            startWidth = root.sidebarWidth
        }
        onPositionChanged: {
            if (pressed) {
                root.sidebarWidth = Math.max(210, Math.min(400,
                    startWidth + mouse.x - pressX))
            }
        }
    }

    Rectangle {
        id: mainPane
        anchors.left: splitter.right
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        radius: 12
        clip: true
        color: root.panelColor(root.c.appBackground, 0.88)

        Rectangle {
            id: header
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 64
            color: root.panelColor(root.c.appBackground, 0.94)
            border.color: "transparent"
            border.width: 0

            Rectangle {
                id: collapseButton
                visible: false
                width: 30
                height: 30
                anchors.left: parent.left
                anchors.leftMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                radius: 6
                color: collapseHover.containsMouse
                    ? root.c.appHover : "transparent"
                Text {
                    anchors.centerIn: parent
                    text: root.sidebarCollapsed ? "▶" : "◀"
                    color: root.c.appTextMuted
                    font.pixelSize: 15
                }
                MouseArea {
                    id: collapseHover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.sidebarCollapsed = !root.sidebarCollapsed
                }
            }

            Column {
                anchors.left: parent.left
                anchors.leftMargin: 28
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3
                Text {
                    text: chatController.currentTitle
                    color: root.c.appText
                    font.family: chatController.sansFamily
                    font.pixelSize: 15
                    font.bold: true
                }
                Text {
                    text: chatController.currentProvider
                        + " · " + chatController.currentModel
                    color: root.c.appTextMuted
                    font.pixelSize: 10
                }
            }
        }

        Rectangle {
            id: errorBanner
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: header.bottom
            anchors.margins: 18
            height: visible ? 42 : 0
            visible: chatController.errorMessage !== ""
            radius: 8
            color: root.c.appErrorSurface
            border.color: root.c.appError
            Text {
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.right: parent.right
                anchors.rightMargin: 34
                anchors.verticalCenter: parent.verticalCenter
                text: chatController.errorMessage
                color: root.c.appError
                elide: Text.ElideRight
                font.pixelSize: 11
            }
            Rectangle {
                width: 22
                height: 22
                anchors.right: parent.right
                anchors.rightMargin: 9
                anchors.verticalCenter: parent.verticalCenter
                color: "transparent"
                Text {
                    anchors.centerIn: parent
                    text: "×"
                    color: root.c.appError
                    font.pixelSize: 17
                }
                MouseArea {
                    anchors.fill: parent
                    onClicked: chatController.clearError()
                }
            }
        }

        ListView {
            id: messageList
            objectName: "messageList"
            visible: true
            anchors.top: errorBanner.visible ? errorBanner.bottom : header.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: composer.top
            width: Math.min(parent.width - 48, 900)
            anchors.topMargin: errorBanner.visible ? 10 : 16
            anchors.bottomMargin: 14
            clip: true
            spacing: 20
            model: chatController.messagesModel
            boundsBehavior: Flickable.StopAtBounds

            onMovementStarted: {
                root.followOutput = false
                resumeFollowTimer.stop()
            }

            onMovementEnded: {
                if (messageScrollBar.atEnd) {
                    root.followOutput = true
                    if (chatController.busy)
                        messageList.positionViewAtEnd()
                }
            }

            WheelHandler {
                acceptedDevices: PointerDevice.Mouse
                onWheel: function(event) {
                    var delta = event.pixelDelta.y !== 0
                        ? event.pixelDelta.y
                        : event.angleDelta.y / 120 * 62
                    messageList.contentY = Math.max(0, Math.min(
                        messageList.contentHeight - messageList.height,
                        messageList.contentY - delta))
                    root.followOutput = false
                    resumeFollowTimer.restart()
                    event.accepted = true
                }
            }

            delegate: Item {
                width: ListView.view.width
                height: bubble.height + 4

                Item {
                    id: messageColumn
                    width: parent.width
                    height: parent.height
                    anchors.horizontalCenter: parent.horizontalCenter

                    Rectangle {
                        id: bubble
                        width: roleName === "user"
                            ? Math.min(parent.width * 0.78, 620)
                            : parent.width
                        height: bubbleContent.implicitHeight
                            + (roleName === "user" || isError ? 24 : 4)
                        anchors.right: roleName === "user"
                            ? parent.right : undefined
                        anchors.left: roleName === "user"
                            ? undefined : parent.left
                    radius: chatController.radiusCard
                    color: roleName === "user"
                        ? root.c.appUserSurface
                        : isError
                            ? root.c.appErrorSurface : "transparent"
                    border.color: isError
                        ? root.c.appError
                        : roleName === "user"
                            ? root.c.appUserBorder : "transparent"
                    border.width: roleName === "user" || isError ? 1 : 0
                    clip: true

                    Column {
                        id: bubbleContent
                        x: roleName === "user" || isError ? 15 : 0
                        y: roleName === "user" || isError ? 11 : 2
                        width: parent.width
                            - (roleName === "user" || isError ? 30 : 0)
                        spacing: 7

                        RowLayout {
                            width: parent.width
                            spacing: 8
                            Text {
                                text: roleName === "user" ? "你" : "NEBULA"
                                color: root.c.appTextFaint
                                font.family: chatController.sansFamily
                                font.pixelSize: 10
                                font.bold: false
                            }
                            Text {
                                visible: isStreaming
                                text: "生成中…"
                                color: root.c.appTextMuted
                                font.pixelSize: 10
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: "复制"
                                color: copyArea.containsMouse
                                    ? root.c.appText : root.c.appTextMuted
                                font.pixelSize: 10
                                MouseArea {
                                    id: copyArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: chatController.copyText(
                                        plainContent || plainReasoning)
                                }
                            }
                            Text {
                                visible: roleName === "assistant"
                                text: "重新生成"
                                color: retryArea.containsMouse
                                    ? root.c.appText : root.c.appTextMuted
                                font.pixelSize: 10
                                MouseArea {
                                    id: retryArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: chatController.regenerateLastResponse()
                                }
                            }
                        }

                        Rectangle {
                            width: parent.width
                            height: reasoningHtml !== ""
                                ? reasoningArea.height + 18 : 0
                            visible: reasoningHtml !== ""
                            radius: 7
                            color: root.c.appCodeSurface
                            border.color: root.c.appBorder
                            TextArea {
                                id: reasoningArea
                                x: 10
                                y: 9
                                width: parent.width - 20
                                height: contentHeight + 2
                                text: reasoningHtml
                                textFormat: TextEdit.RichText
                                color: root.c.appTextMuted
                                wrapMode: TextEdit.Wrap
                                readOnly: true
                                selectByMouse: true
                                selectByKeyboard: true
                                padding: 0
                                selectionColor: root.c.appSelection
                                font.family: chatController.sansFamily
                                font.pixelSize: 11
                                background: Rectangle { color: "transparent" }
                            }
                        }

                        Column {
                            width: parent.width
                            spacing: 10

                            Repeater {
                                model: blocks

                                delegate: Column {
                                    id: markdownBlock
                                    width: parent.width
                                    spacing: 6
                                    property var entry: modelData

                                    TextArea {
                                        visible: entry.type === "paragraph"
                                            || entry.type === "list"
                                        width: parent.width
                                        height: contentHeight + 2
                                        text: entry.html || ""
                                        textFormat: TextEdit.RichText
                                        color: isError
                                            ? root.c.appError : root.c.appText
                                        wrapMode: TextEdit.Wrap
                                        readOnly: true
                                        selectByMouse: true
                                        selectByKeyboard: true
                                        padding: 0
                                        selectionColor: root.c.appSelection
                                        font.family: chatController.sansFamily
                                        font.pixelSize: chatController.bodyPointSize
                                        background: Rectangle {
                                            color: "transparent"
                                        }
                                        onLinkActivated: chatController.openExternalLink(link)
                                    }

                                    TextArea {
                                        visible: entry.type === "heading"
                                        width: parent.width
                                        height: contentHeight + 5
                                        text: entry.html || ""
                                        textFormat: TextEdit.RichText
                                        color: root.c.appText
                                        wrapMode: TextEdit.Wrap
                                        readOnly: true
                                        selectByMouse: true
                                        selectByKeyboard: true
                                        padding: 0
                                        selectionColor: root.c.appSelection
                                        font.family: chatController.sansFamily
                                        font.pixelSize: entry.level === 1
                                            ? 21 : (entry.level === 2 ? 16 : 13)
                                        font.bold: true
                                        background: Rectangle {
                                            color: "transparent"
                                        }
                                    }

                                    Rectangle {
                                        visible: entry.type === "quote"
                                        width: parent.width
                                        height: quoteText.height + 18
                                        radius: 7
                                        color: Qt.rgba(root.c.appCodeSurface.r,
                                            root.c.appCodeSurface.g,
                                            root.c.appCodeSurface.b, 0.55)
                                        border.color: root.c.appBorder

                                        Rectangle {
                                            width: 3
                                            height: parent.height - 12
                                            x: 1
                                            y: 6
                                            radius: 2
                                            color: root.c.appAccent
                                        }
                                        TextArea {
                                            id: quoteText
                                            x: 12
                                            y: 8
                                            width: parent.width - 22
                                            height: contentHeight + 2
                                            text: entry.html || ""
                                            textFormat: TextEdit.RichText
                                            color: root.c.appTextMuted
                                            wrapMode: TextEdit.Wrap
                                            readOnly: true
                                            selectByMouse: true
                                            selectByKeyboard: true
                                            padding: 0
                                            selectionColor: root.c.appSelection
                                            font.family: chatController.sansFamily
                                            font.pixelSize: chatController.bodyPointSize
                                            background: Rectangle {
                                                color: "transparent"
                                            }
                                        }
                                    }

                                    Rectangle {
                                        visible: entry.type === "code"
                                        width: parent.width
                                        height: 30
                                            + Math.max(30,
                                                codeTextArea.contentHeight + 24)
                                        radius: 8
                                        color: root.c.appCodeSurface
                                        border.color: root.c.appBorder
                                        clip: true

                                        Column {
                                            id: codeContent
                                            width: parent.width
                                            spacing: 0

                                            Rectangle {
                                                width: parent.width
                                                height: 30
                                                color: Qt.rgba(
                                                    root.c.appTextMuted.r,
                                                    root.c.appTextMuted.g,
                                                    root.c.appTextMuted.b, 0.08)
                                                Text {
                                                    anchors.left: parent.left
                                                    anchors.leftMargin: 10
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: entry.language || "code"
                                                    color: root.c.appTextMuted
                                                    font.pixelSize: 10
                                                }
                                                Text {
                                                    anchors.right: parent.right
                                                    anchors.rightMargin: 10
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    text: "复制"
                                                    color: codeCopyArea.containsMouse
                                                        ? root.c.appText : root.c.appTextMuted
                                                    font.pixelSize: 10
                                                    MouseArea {
                                                        id: codeCopyArea
                                                        anchors.fill: parent
                                                        hoverEnabled: true
                                                        cursorShape: Qt.PointingHandCursor
                                                        onClicked: chatController.copyText(
                                                            entry.code || "")
                                                    }
                                                }
                                            }

                                            TextArea {
                                                id: codeTextArea
                                                width: parent.width
                                                // TextArea.contentHeight 不包含 padding，
                                                // 代码块上下各 12px，必须一起计入高度。
                                                height: contentHeight + 26
                                                text: (entry.html
                                                    && entry.html.length > 0)
                                                    ? entry.html : (entry.code || "")
                                                textFormat: TextEdit.RichText
                                                color: root.c.appCodeText
                                                wrapMode: TextEdit.WrapAnywhere
                                                readOnly: true
                                                selectByMouse: true
                                                selectByKeyboard: true
                                                padding: 12
                                                selectionColor: root.c.appSelection
                                                font.family: "Consolas"
                                                font.pixelSize: chatController.codePointSize
                                                background: Rectangle {
                                                    color: "transparent"
                                                }
                                            }
                                        }
                                    }

                                    Column {
                                        visible: entry.type === "table"
                                        width: parent.width
                                        spacing: 0

                                        Row {
                                            width: parent.width
                                            Repeater {
                                                model: entry.headers || []
                                                Rectangle {
                                                    width: markdownBlock.width
                                                        / Math.max(1, entry.columns || 1)
                                                    height: headerCell.height + 14
                                                    color: Qt.rgba(
                                                        root.c.appTextMuted.r,
                                                        root.c.appTextMuted.g,
                                                        root.c.appTextMuted.b, 0.12)
                                                    border.color: root.c.appBorder
                                                    TextArea {
                                                        id: headerCell
                                                        x: 8
                                                        y: 7
                                                        width: parent.width - 16
                                                        height: contentHeight + 2
                                                        text: modelData
                                                        textFormat: TextEdit.RichText
                                                        color: root.c.appText
                                                        wrapMode: TextEdit.Wrap
                                                        readOnly: true
                                                        selectByMouse: true
                                                        selectByKeyboard: true
                                                        padding: 0
                                                        font.family: chatController.sansFamily
                                                        font.pixelSize: chatController.bodyPointSize
                                                        font.bold: true
                                                        background: Rectangle {
                                                            color: "transparent"
                                                        }
                                                    }
                                                }
                                            }
                                        }

                                        Repeater {
                                            model: entry.rows || []
                                            Row {
                                                width: parent.width
                                                property var rowData: modelData
                                                property var cells:
                                                    rowData.cells || []
                                                Repeater {
                                                    model: parent.cells
                                                    Rectangle {
                                                        width: markdownBlock.width
                                                            / Math.max(1,
                                                                markdownBlock.entry.columns || 1)
                                                        height: rowCell.height + 14
                                                        color: parent.rowData.index % 2 === 1
                                                                ? Qt.rgba(
                                                                    root.c.appTextMuted.r,
                                                                    root.c.appTextMuted.g,
                                                                    root.c.appTextMuted.b, 0.045)
                                                                : "transparent"
                                                        border.color: root.c.appBorder
                                                        TextArea {
                                                            id: rowCell
                                                            x: 8
                                                            y: 7
                                                            width: parent.width - 16
                                                            height: contentHeight + 2
                                                            text: modelData
                                                            textFormat: TextEdit.RichText
                                                            color: root.c.appText
                                                            wrapMode: TextEdit.Wrap
                                                            readOnly: true
                                                            selectByMouse: true
                                                            selectByKeyboard: true
                                                            padding: 0
                                                            font.family: chatController.sansFamily
                                                            font.pixelSize: chatController.bodyPointSize
                                                            background: Rectangle {
                                                                color: "transparent"
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }

                                    Rectangle {
                                        visible: entry.type === "rule"
                                        width: parent.width
                                        height: 1
                                        color: root.c.appBorder
                                    }
                                }
                            }

                            Text {
                                visible: isStreaming
                                    && (blocks ? blocks.length === 0 : true)
                                text: "思考中…"
                                color: root.c.appTextMuted
                                font.family: chatController.sansFamily
                                font.pixelSize: chatController.bodyPointSize
                            }
                        }
                    }
                    }
                }
            }
        }

        ChatScrollBar {
            id: messageScrollBar
            objectName: "messageScrollBar"
            anchors.top: messageList.top
            anchors.bottom: messageList.bottom
            anchors.right: parent.right
            anchors.rightMargin: 2
            flickable: messageList
            handleColor: root.c.appBorderStrong

            onInteractionStarted: {
                root.followOutput = false
                resumeFollowTimer.stop()
            }
            onInteractionEnded: {
                if (atEnd) {
                    root.followOutput = true
                    if (chatController.busy)
                        messageList.positionViewAtEnd()
                }
            }
        }

        Column {
            id: emptyState
            visible: chatController.messageCount === 0
            anchors.centerIn: parent
            width: Math.min(parent.width - 100, 560)
            spacing: 12
            Rectangle {
                width: 46
                height: 46
                radius: 12
                anchors.horizontalCenter: parent.horizontalCenter
                color: root.c.appText
                Text {
                    anchors.centerIn: parent
                    text: "N"
                    color: root.c.appAccentText
                    font.pixelSize: 21
                    font.bold: true
                }
            }
            Text {
                width: parent.width
                text: "今天想构建什么？"
                color: root.c.appText
                horizontalAlignment: Text.AlignHCenter
                font.family: chatController.sansFamily
                font.pixelSize: 26
                font.bold: true
            }
            Text {
                width: parent.width
                text: "这是 QML 版对话工作区，配置和会话与 Widget 版共享。"
                color: root.c.appTextMuted
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                font.pixelSize: 13
            }
        }

        Rectangle {
            id: composer
            width: Math.min(parent.width - 56, 900)
            height: 132
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            radius: Math.max(16, chatController.radiusCard)
            color: root.panelColor(root.c.appSurface, 0.94)
            border.color: root.c.appBorder
            border.width: 1

            Rectangle {
                id: inputPanel
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 15
                anchors.rightMargin: 15
                anchors.topMargin: 12
                height: 70
                color: "transparent"

                TextArea {
                    id: inputArea
                    anchors.fill: parent
                    wrapMode: TextArea.Wrap
                    placeholderText: "向 Nebula 描述任务，或粘贴代码…"
                    color: root.c.appText
                    placeholderTextColor: root.c.appTextFaint
                    font.family: chatController.sansFamily
                    font.pixelSize: chatController.bodyPointSize
                    background: Item {}
                    enabled: !chatController.busy
                    Keys.onPressed: {
                        if ((event.key === Qt.Key_Return
                             || event.key === Qt.Key_Enter)
                            && !(event.modifiers & Qt.ShiftModifier)) {
                            event.accepted = true
                            var prompt = inputArea.text.trim()
                            if (prompt.length > 0) {
                                root.resumeConversationFollowing()
                                chatController.sendMessage(prompt)
                                inputArea.clear()
                            }
                        }
                    }
                }
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 17
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 13
                text: "Enter 发送  ·  Shift+Enter 换行"
                color: root.c.appTextFaint
                font.pixelSize: 10
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 10
                spacing: 8

                NebulaComboBox {
                    id: modelCombo
                    width: 160
                    height: 34
                    model: chatController.modelChoices
                    colors: root.c
                    currentIndex: {
                        var index = model.indexOf(chatController.currentModel)
                        return index >= 0 ? index : 0
                    }
                    onActivated: root.chooseModelIndex(index)
                    onOptionActivated: root.chooseModelIndex(optionIndex)
                }

                Rectangle {
                    width: 40
                    height: 40
                    radius: 20
                    color: chatController.busy
                        ? root.c.appErrorSurface : root.c.appText
                    border.color: chatController.busy
                        ? root.c.appError : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: chatController.busy ? "■" : "↑"
                        color: chatController.busy
                            ? root.c.appError : root.c.appBackground
                        font.pixelSize: 19
                        font.bold: true
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (chatController.busy) {
                                chatController.cancelRequest()
                            } else {
                                var prompt = inputArea.text.trim()
                                if (prompt.length > 0) {
                                    root.resumeConversationFollowing()
                                    chatController.sendMessage(prompt)
                                    inputArea.clear()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    }

    // 窗口最外层细边框与 DWM 投影配合；不参与鼠标命中。
    Rectangle {
        anchors.fill: parent
        anchors.margins: 0.5
        radius: 12
        color: "transparent"
        border.color: root.c.appBorderStrong
        border.width: 1
        z: 1900
    }

    // FramelessWindowHint 移除系统边框后，用窄命中区恢复八方向缩放。
    MouseArea {
        width: 6
        height: parent.height
        anchors.left: parent.left
        cursorShape: Qt.SizeHorCursor
        z: 2000
        onPressed: root.startSystemResize(Qt.LeftEdge)
    }
    MouseArea {
        width: 6
        height: parent.height
        anchors.right: parent.right
        cursorShape: Qt.SizeHorCursor
        z: 2000
        onPressed: root.startSystemResize(Qt.RightEdge)
    }
    MouseArea {
        width: parent.width
        height: 6
        anchors.top: parent.top
        cursorShape: Qt.SizeVerCursor
        z: 2000
        onPressed: root.startSystemResize(Qt.TopEdge)
    }
    MouseArea {
        width: parent.width
        height: 6
        anchors.bottom: parent.bottom
        cursorShape: Qt.SizeVerCursor
        z: 2000
        onPressed: root.startSystemResize(Qt.BottomEdge)
    }
    MouseArea {
        width: 10
        height: 10
        anchors.left: parent.left
        anchors.top: parent.top
        cursorShape: Qt.SizeFDiagCursor
        z: 2001
        onPressed: root.startSystemResize(Qt.LeftEdge | Qt.TopEdge)
    }
    MouseArea {
        width: 10
        height: 10
        anchors.right: parent.right
        anchors.top: parent.top
        cursorShape: Qt.SizeBDiagCursor
        z: 2001
        onPressed: root.startSystemResize(Qt.RightEdge | Qt.TopEdge)
    }
    MouseArea {
        width: 10
        height: 10
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        cursorShape: Qt.SizeBDiagCursor
        z: 2001
        onPressed: root.startSystemResize(Qt.LeftEdge | Qt.BottomEdge)
    }
    MouseArea {
        width: 10
        height: 10
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        cursorShape: Qt.SizeFDiagCursor
        z: 2001
        onPressed: root.startSystemResize(Qt.RightEdge | Qt.BottomEdge)
    }

    Image {
        id: oldThemeImage
        anchors.fill: parent
        visible: false
        cache: false
        asynchronous: false
        fillMode: Image.Stretch
        layer.enabled: true
        onStatusChanged: {
            if (!root.themeTransitionRunning)
                return
            if (status === Image.Ready) {
                snapshotDelay.restart()
            } else if (status === Image.Error) {
                chatController.selectTheme(root.pendingThemeId)
                themeCombo.enabled = true
                root.themeTransitionRunning = false
            }
        }
    }

    ShaderEffect {
        id: themeReveal
        anchors.fill: parent
        z: 1000
        visible: false
        enabled: false

        property variant sourceTexture: oldThemeImage
        property real revealRadius: 0
        property real centerX: root.themeTransitionCenter.x
        property real centerY: root.themeTransitionCenter.y
        property real viewportWidth: width
        property real viewportHeight: height

        fragmentShader: "
            varying highp vec2 qt_TexCoord0;
            uniform sampler2D sourceTexture;
            uniform highp float revealRadius;
            uniform highp float centerX;
            uniform highp float centerY;
            uniform highp float viewportWidth;
            uniform highp float viewportHeight;
            uniform highp float qt_Opacity;
            void main() {
                highp vec2 pixel = qt_TexCoord0
                    * vec2(viewportWidth, viewportHeight);
                highp float distanceToCenter =
                    distance(pixel, vec2(centerX, centerY));
                highp float mask = smoothstep(
                    revealRadius - 1.0, revealRadius + 1.0,
                    distanceToCenter);
                gl_FragColor = texture2D(sourceTexture, qt_TexCoord0)
                    * mask * qt_Opacity;
            }"
    }

    Timer {
        id: snapshotCaptureTimer
        interval: 28
        onTriggered: {
            var snapshot = chatController.captureThemeSnapshot()
            if (snapshot === "") {
                chatController.selectTheme(root.pendingThemeId)
                themeCombo.enabled = true
                root.themeTransitionRunning = false
                return
            }
            oldThemeImage.source = ""
            oldThemeImage.source = snapshot
            if (oldThemeImage.status === Image.Ready)
                snapshotDelay.restart()
        }
    }

    Timer {
        id: snapshotDelay
        interval: 34
        onTriggered: {
            chatController.selectTheme(root.pendingThemeId)
            themeReveal.visible = true
            themeReveal.revealRadius = 0
            themeSwitchAnimation.restart()
        }
    }

    SequentialAnimation {
        id: themeSwitchAnimation

        NumberAnimation {
            target: themeReveal
            property: "revealRadius"
            from: 0
            to: root.themeTransitionDiameter / 2
            duration: 680
            easing.type: Easing.InOutCubic
        }

        ScriptAction {
            script: {
                themeReveal.visible = false
                oldThemeImage.source = ""
                themeCombo.enabled = true
                root.themeTransitionRunning = false
            }
        }
    }

    Connections {
        target: chatController
        function onMessageRevisionChanged() {
            followDebounce.restart()
        }
        function onSettingsRequested(message) {
            root.showSettings()
        }
        function onThemeSwitchPreviewRequested(themeId) {
            root.selectThemeById(themeId)
        }
        function onThemeChanged() {
            root.scrollConversationToEnd()
        }
        function onCurrentChanged() {
            root.rememberNavigation()
        }
    }

    Component.onCompleted: {
        inputArea.forceActiveFocus()
        messageList.positionViewAtEnd()
        root.rememberNavigation()
        if (openSettingsOnStart)
            root.showSettings()
    }
}
