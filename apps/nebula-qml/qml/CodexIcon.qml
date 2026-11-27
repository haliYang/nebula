import QtQuick 2.15
import QtGraphicalEffects 1.15

/**
 * 统一的 Codex 线性 SVG 图标。
 *
 * SVG 本身使用中性黑色描边，由 ColorOverlay 在运行时替换成当前主题色。
 * 这样同一份资源可以同时用于浅色、深色和自定义主题。
 */
Item {
    id: root

    property url source
    property color color: "#1F1F1F"
    property int iconSize: 18

    implicitWidth: iconSize
    implicitHeight: iconSize

    Image {
        id: iconImage
        anchors.fill: parent
        source: root.source
        sourceSize: Qt.size(root.iconSize * 2, root.iconSize * 2)
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        visible: false
    }

    ColorOverlay {
        anchors.fill: iconImage
        source: iconImage
        color: root.color
        cached: true
    }
}
