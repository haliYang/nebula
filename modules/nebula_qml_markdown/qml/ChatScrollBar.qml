import QtQuick 2.15

/**
 * 变高聊天消息列表使用的垂直滚动条。
 *
 * Qt Quick Controls 2 的附加式 ScrollBar 依赖 ListView.visibleArea。当
 * ListView 使用高动态高度的 Markdown 委托时，Qt 5.15 可能给出超过 0..1
 * 的位置值，导致滑块跑出轨道、向上拖动失效。这里直接根据 contentY 和
 * contentHeight 计算滑块位置，并在拖动时显式钳制内容范围。
 */
Item {
    id: root

    property Flickable flickable: null
    property color handleColor: "#888888"
    readonly property real maximumContentY:
        flickable ? Math.max(0, flickable.contentHeight - flickable.height) : 0
    readonly property bool needed: maximumContentY > 0.5
    readonly property bool atEnd:
        !needed || Math.abs(flickable.contentY - maximumContentY) <= 1.5
    readonly property real thumbHeight:
        flickable
            ? Math.max(36, height * Math.min(1,
                flickable.height / Math.max(1, flickable.contentHeight)))
            : 36
    readonly property real thumbTravel:
        Math.max(1, height - thumbHeight)
    readonly property real thumbY:
        needed
            ? Math.max(0, Math.min(thumbTravel,
                flickable.contentY / maximumContentY * thumbTravel))
            : 0
    readonly property bool dragging: interaction.pressed

    signal interactionStarted()
    signal interactionEnded()

    width: 14
    visible: needed
    z: 50

    function scrollTo(y) {
        if (!flickable)
            return
        flickable.contentY = Math.max(
            0, Math.min(maximumContentY, y))
    }

    MouseArea {
        id: interaction
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton
        preventStealing: true
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor

        property real pressY: 0
        property real pressContentY: 0

        onPressed: {
            if (!root.flickable)
                return

            root.interactionStarted()

            // 点击滑块以外的轨道区域时，先把滑块中心移动到鼠标位置，
            // 随后继续用同一次鼠标按下事件拖动。
            if (mouse.y < root.thumbY
                || mouse.y > root.thumbY + root.thumbHeight) {
                const targetThumbTop = Math.max(0, Math.min(
                    root.thumbTravel, mouse.y - root.thumbHeight / 2))
                root.scrollTo(
                    targetThumbTop / root.thumbTravel
                    * root.maximumContentY)
            }

            pressY = mouse.y
            pressContentY = root.flickable.contentY
        }

        onPositionChanged: {
            if (!pressed || !root.flickable)
                return
            const scale = root.maximumContentY / root.thumbTravel
            root.scrollTo(
                pressContentY + (mouse.y - pressY) * scale)
        }

        onReleased: root.interactionEnded()
        onCanceled: root.interactionEnded()
    }

    Rectangle {
        x: (root.width - width) / 2
        y: root.thumbY
        width: interaction.pressed || interaction.containsMouse ? 6 : 4
        height: root.thumbHeight
        radius: width / 2
        color: root.handleColor
        opacity: interaction.pressed || interaction.containsMouse ? 0.9 : 0.45

        Behavior on width {
            NumberAnimation { duration: 100 }
        }
        Behavior on opacity {
            NumberAnimation { duration: 120 }
        }
    }
}
