import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    id: root
    property var c: chatFeed.themeColors
    property bool following: true

    function imageFillMode(name) {
        if (name === "contain")
            return Image.PreserveAspectFit
        if (name === "tile")
            return Image.Tile
        return Image.PreserveAspectCrop
    }

    Rectangle {
        anchors.fill: parent
        color: root.c.appBackground
    }

    Image {
        anchors.fill: parent
        source: chatFeed.backgroundImageSource
        fillMode: root.imageFillMode(chatFeed.backgroundImageFit)
        opacity: chatFeed.backgroundImageOpacity
        smooth: true
        cache: true
        visible: chatFeed.hasBackgroundImage
    }

    Rectangle {
        anchors.fill: parent
        color: root.c.appBackground
        opacity: chatFeed.hasBackgroundImage ? 0.08 : 0
    }

    ListView {
        id: messageList
        objectName: "messageList"
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        // Widget 壳层可能被拉得非常宽。与独立 QML 前端保持一致，把消息流
        // 限制在可读列宽内并居中，而不是让每张卡片无条件铺满右侧区域。
        width: Math.min(parent.width - 44, 1024)
        anchors.topMargin: 14
        anchors.bottomMargin: 10
        clip: true
        spacing: 16
        model: chatFeed.messagesModel
        boundsBehavior: Flickable.StopAtBounds

        onMovementStarted: {
            root.following = false
            resumeFollowTimer.stop()
        }

        onMovementEnded: {
            // 仅当用户回到列表末尾时恢复跟随；停在中间阅读时保持当前位置。
            if (verticalScrollBar.atEnd) {
                root.following = true
                if (chatFeed.busy)
                    messageList.positionViewAtEnd()
            }
        }

        WheelHandler {
            acceptedDevices: PointerDevice.Mouse
            onWheel: function(event) {
                const delta = event.pixelDelta.y !== 0
                    ? event.pixelDelta.y
                    : event.angleDelta.y / 120 * 62
                messageList.contentY = Math.max(0, Math.min(
                    messageList.contentHeight - messageList.height,
                    messageList.contentY - delta))
                root.following = false
                resumeFollowTimer.restart()
                event.accepted = true
            }
        }

        delegate: Item {
            width: ListView.view.width
            height: bubble.height + 4

            Rectangle {
                id: bubble
                width: roleName === "user"
                    ? Math.min(parent.width * 0.78, 730)
                    : Math.min(parent.width - 16, 960)
                height: bubbleContent.implicitHeight + 28
                anchors.right: roleName === "user" ? parent.right : undefined
                anchors.left: roleName === "user" ? undefined : parent.left
                radius: chatFeed.radiusCard
                color: roleName === "user"
                    ? root.c.appUserSurface
                    : isError ? root.c.appErrorSurface : root.c.appSurface
                border.color: isError
                    ? root.c.appError
                    : roleName === "user"
                        ? root.c.appUserBorder : root.c.appBorder
                border.width: 1
                clip: true

                Column {
                    id: bubbleContent
                    x: 16
                    y: 13
                    width: parent.width - 32
                    spacing: 8

                    Row {
                        width: parent.width
                        spacing: 8
                        Text {
                            text: roleName === "user" ? "你" : "NEBULA"
                            color: roleName === "user"
                                ? root.c.appAccent : root.c.appSuccess
                            font.family: chatFeed.sansFamily
                            font.pixelSize: 11
                            font.bold: true
                        }
                        Text {
                            visible: isStreaming
                            text: "生成中…"
                            color: root.c.appTextMuted
                            font.pixelSize: 10
                        }
                        Item {
                            width: parent.width - 180
                            height: 1
                        }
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
                                onClicked: chatFeed.copyText(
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
                                onClicked: chatFeed.requestRegenerate()
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: reasoningContent.height + 18
                        visible: reasoningHtml !== ""
                        radius: 8
                        color: root.c.appCodeSurface
                        border.color: root.c.appBorder

                        MarkdownContentView {
                            id: reasoningContent
                            x: 10
                            y: 9
                            width: parent.width - 20
                            blocks: reasoningBlocks || []
                            themeColors: root.c
                            sansFamily: chatFeed.sansFamily
                            monoFamily: chatFeed.monoFamily
                            bodyPixelSize: Math.max(
                                11, chatFeed.markdownBodyPixelSize - 2)
                            codePixelSize: chatFeed.markdownCodePixelSize
                            cardRadius: chatFeed.radiusCard
                            linkEnabled: true
                            onLinkActivated: chatFeed.openExternalLink(link)
                            onCopyRequested: chatFeed.copyText(text)
                        }
                    }

                    Column {
                        width: parent.width
                        spacing: 10

                        MarkdownContentView {
                            width: parent.width
                            blocks: model.blocks || []
                            themeColors: root.c
                            sansFamily: chatFeed.sansFamily
                            monoFamily: chatFeed.monoFamily
                            bodyPixelSize: chatFeed.markdownBodyPixelSize
                            codePixelSize: chatFeed.markdownCodePixelSize
                            cardRadius: chatFeed.radiusCard
                            linkEnabled: true
                            onLinkActivated: chatFeed.openExternalLink(link)
                            onCopyRequested: chatFeed.copyText(text)
                        }
                    }
                }
            }
        }
    }

    ChatScrollBar {
        id: verticalScrollBar
        objectName: "messageScrollBar"
        anchors.top: messageList.top
        anchors.bottom: messageList.bottom
        anchors.right: messageList.right
        flickable: messageList
        handleColor: root.c.appBorderStrong

        onInteractionStarted: {
            root.following = false
            resumeFollowTimer.stop()
        }
        onInteractionEnded: {
            if (atEnd) {
                root.following = true
                if (chatFeed.busy)
                    messageList.positionViewAtEnd()
            }
        }
    }

    Column {
        visible: chatFeed.messageCount === 0
        anchors.centerIn: parent
        width: Math.min(parent.width - 100, 560)
        spacing: 12
        Rectangle {
            width: 58
            height: 58
            radius: 16
            anchors.horizontalCenter: parent.horizontalCenter
            gradient: Gradient {
                GradientStop { position: 0; color: root.c.appAccent }
                GradientStop { position: 1; color: root.c.appSuccess }
            }
            Text {
                anchors.centerIn: parent
                text: "N"
                color: root.c.appAccentText
                font.pixelSize: 28
                font.bold: true
            }
        }
        Text {
            width: parent.width
            text: "今天想构建什么？"
            color: root.c.appText
            horizontalAlignment: Text.AlignHCenter
            font.family: chatFeed.sansFamily
            font.pixelSize: 28
            font.bold: true
        }
        Text {
            width: parent.width
            text: "这是 Widget 主窗口中的 QML Markdown 混合渲染区。"
            color: root.c.appTextMuted
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            font.pixelSize: 13
        }
    }

    Timer {
        id: followDebounce
        interval: 45
        onTriggered: {
            if (chatFeed.busy && root.following)
                messageList.positionViewAtEnd()
        }
    }

    Timer {
        id: resumeFollowTimer
        interval: 1400
        onTriggered: {
            root.following = verticalScrollBar.atEnd
            if (chatFeed.busy && root.following)
                messageList.positionViewAtEnd()
        }
    }

    Connections {
        target: chatFeed
        function onMessageRevisionChanged() {
            if (chatFeed.busy && root.following
                && !verticalScrollBar.dragging)
                followDebounce.restart()
        }
        function onFollowingChanged(value) {
            if (value)
                messageList.positionViewAtEnd()
        }
    }
}
