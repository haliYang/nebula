import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    id: root

    property string html: ""
    property bool darkTheme: true
    property color backgroundColor: darkTheme ? "#0f161f" : "#ffffff"
    property color foregroundColor: darkTheme ? "#dce5f0" : "#273142"
    property color mutedColor: darkTheme ? "#8fa1b7" : "#64748b"
    property color accentColor: darkTheme ? "#7dd3fc" : "#0369a1"
    property color selectionColor: darkTheme ? "#245777" : "#b9dcff"
    property string sansFamily: "Microsoft YaHei UI"
    property int jumpPosition: -1
    property int jumpSerial: 0
    property real scrollRatio: 0
    property int scrollSerial: 0

    onJumpSerialChanged: {
        if (jumpPosition < 0)
            return
        var target = content.positionToRectangle(jumpPosition)
        var maximum = Math.max(0, viewport.contentHeight - viewport.height)
        viewport.contentY = Math.max(0, Math.min(maximum, target.y))
    }

    onScrollSerialChanged: {
        Qt.callLater(root.syncScrollPosition)
    }

    function syncScrollPosition() {
        var maximum = Math.max(0, viewport.contentHeight - viewport.height)
        viewport.contentY = maximum * Math.max(0, Math.min(1, scrollRatio))
    }

    Rectangle {
        anchors.fill: parent
        color: root.backgroundColor
    }

    Flickable {
        id: viewport
        objectName: "markdownViewport"
        anchors.fill: parent
        anchors.margins: 18
        clip: true
        contentWidth: width
        contentHeight: content.height
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar {
            id: verticalScrollBar
            policy: ScrollBar.AsNeeded
            width: 10
            background: Rectangle {
                implicitWidth: 10
                color: "transparent"
            }
            contentItem: Rectangle {
                implicitWidth: 8
                radius: 4
                color: verticalScrollBar.pressed
                    ? root.accentColor
                    : Qt.rgba(root.mutedColor.r,
                              root.mutedColor.g,
                              root.mutedColor.b, 0.58)
                opacity: verticalScrollBar.active ? 1.0 : 0.72
            }
        }

        TextEdit {
            id: content
            objectName: "markdownContent"
            width: viewport.width
            height: Math.max(contentHeight + 20, viewport.height)
            text: root.html
            textFormat: TextEdit.RichText
            wrapMode: TextEdit.Wrap
            readOnly: true
            selectByMouse: true
            selectByKeyboard: true
            color: root.foregroundColor
            selectionColor: root.selectionColor
            font.family: root.sansFamily
            font.pixelSize: 15
            onLinkActivated: markdownEditor.openPreviewLink(link)
        }
    }
}
