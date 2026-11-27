import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    id: root

    property url iconSource
    property color iconColor: "#1F1F1F"
    property color hoverColor: "#ECECEC"
    property bool destructive: false
    property string tooltip
    property int buttonWidth: 32
    property int buttonHeight: 32
    signal clicked()

    implicitWidth: buttonWidth
    implicitHeight: buttonHeight
    opacity: enabled ? 1.0 : 0.38

    Rectangle {
        anchors.fill: parent
        radius: root.buttonWidth > 40 ? 0 : 7
        color: hover.containsMouse && root.enabled
            ? (root.destructive ? "#D84A4A" : root.hoverColor)
            : "transparent"
    }

    CodexIcon {
        anchors.centerIn: parent
        iconSize: root.buttonWidth > 40 ? 14 : 18
        source: root.iconSource
        color: hover.containsMouse && root.destructive
            ? "#FFFFFF" : root.iconColor
    }

    MouseArea {
        id: hover
        anchors.fill: parent
        enabled: root.enabled
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        ToolTip.visible: hovered && root.tooltip !== ""
        ToolTip.text: root.tooltip
        onClicked: root.clicked()
    }
}
