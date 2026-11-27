import QtQuick 2.15
import QtQuick.Controls 2.15

/**
 * 跟随主题色的下拉菜单。
 *
 * Qt Quick Controls 的默认 Menu 在深色主题中仍使用浅色系统配色，这里
 * 统一覆盖菜单背景、文字和悬停颜色，避免主题切换后出现白底白字。
 */
Menu {
    id: control

    property var colors

    delegate: MenuItem {
        id: menuItem
        implicitHeight: 32
        implicitWidth: 180

        contentItem: Text {
            leftPadding: 12
            rightPadding: 12
            text: menuItem.text
            color: control.colors ? control.colors.appText : "#1F1F1F"
            font.family: chatController.sansFamily
            font.pixelSize: 12
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }

        background: Rectangle {
            radius: 6
            color: menuItem.highlighted && control.colors
                ? control.colors.appSelected
                : "transparent"
        }
    }

    background: Rectangle {
        color: control.colors
            ? control.colors.appSurfaceRaised : "#FFFFFF"
        border.color: control.colors
            ? control.colors.appBorderStrong : "#D5D5D0"
        radius: 8
    }
}
