import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    id: root

    property var entry: ({})
    property string sansFamily: "Microsoft YaHei UI"
    property string monoFamily: "Consolas"
    property int codePixelSize: 13
    property int cardRadius: 8
    property color textColor: "#E8EDF5"
    property color mutedColor: "#929CAD"
    property color borderColor: "#3B4452"
    property color codeSurfaceColor: "#0B0F14"
    property color codeTextColor: "#D8E1EF"
    property color accentColor: "#84B4FF"
    property color selectionColor: "#4069A6"

    signal copyRequested(string text)

    height: toolbar.height + codeText.height + 1
    radius: Math.max(4, cardRadius - 3)
    color: codeSurfaceColor
    border.color: borderColor
    border.width: 1
    clip: true

    Rectangle {
        id: toolbar
        width: parent.width
        height: 31
        color: Qt.rgba(textColor.r, textColor.g, textColor.b, 0.06)

        Rectangle {
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            width: languageText.width + 12
            height: 18
            radius: 4
            color: Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.10)
            Text {
                id: languageText
                anchors.centerIn: parent
                text: root.entry.languageLabel
                    || root.entry.language || "CODE"
                color: root.accentColor
                font.family: root.monoFamily
                font.pixelSize: Math.max(9, root.codePixelSize - 2)
                font.bold: true
            }
        }

        Text {
            id: copyLabel
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: "复制"
            color: copyArea.containsMouse
                ? root.textColor : root.mutedColor
            font.family: root.sansFamily
            font.pixelSize: Math.max(9, root.codePixelSize - 2)

            MouseArea {
                id: copyArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.copyRequested(root.entry.code || "")
            }
        }

        Text {
            anchors.right: copyLabel.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            text: root.entry.lineCount > 0
                ? root.entry.lineCount + " 行" : ""
            color: root.mutedColor
            font.family: root.sansFamily
            font.pixelSize: Math.max(9, root.codePixelSize - 3)
        }
    }

    TextArea {
        id: codeText
        y: toolbar.height
        width: parent.width
        height: contentHeight + 28
        text: (root.entry.html && root.entry.html.length > 0)
            ? root.entry.html : (root.entry.code || "")
        textFormat: TextEdit.RichText
        color: root.codeTextColor
        wrapMode: TextEdit.WrapAnywhere
        readOnly: true
        selectByMouse: true
        selectByKeyboard: true
        padding: 14
        selectionColor: root.selectionColor
        font.family: root.monoFamily
        font.pixelSize: root.codePixelSize
        background: Item {}
    }
}
