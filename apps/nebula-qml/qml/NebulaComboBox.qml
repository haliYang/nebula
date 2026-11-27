import QtQuick 2.15
import QtQuick.Controls 2.15

ComboBox {
    id: control

    // 自定义 delegate 必须显式广播选择事件。QComboBox 默认 delegate 会
    // 触发 activated，但完全替换 delegate 后该行为在 Qt 5 中不可靠。
    signal optionActivated(int optionIndex)

    property var colors
    property color accentColor: colors ? colors.appAccent : "#4F8DF7"
    property color textColor: colors ? colors.appText : "#E8EDF5"
    property color mutedColor: colors ? colors.appTextMuted : "#929CAD"
    property color surfaceColor: colors ? colors.appSurface : "#181D24"
    property color borderColor: colors ? colors.appBorder : "#2A323D"
    property color hoverColor: colors ? colors.appHover : "#232B35"
    property color selectedColor: colors ? colors.appSelected : "#273646"

    implicitHeight: 34
    font.family: chatController.sansFamily
    font.pixelSize: 11

    background: Rectangle {
        color: control.surfaceColor
        border.color: control.hovered
            ? (control.colors ? control.colors.appBorderStrong
                              : control.borderColor)
            : control.borderColor
        radius: 7
    }

    contentItem: Text {
        leftPadding: 9
        rightPadding: control.indicator.width + 6
        text: control.displayText
        color: control.textColor
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
        font: control.font
    }

    indicator: Text {
        x: control.width - width - 9
        y: (control.height - height) / 2
        text: "⌄"
        color: control.mutedColor
        font.pixelSize: 14
    }

    delegate: ItemDelegate {
        id: option
        width: control.width
        height: 34
        highlighted: control.highlightedIndex === index
        padding: 0

        contentItem: Text {
            leftPadding: 10
            rightPadding: 10
            text: control.textRole.length > 0
                ? (modelData[control.textRole] !== undefined
                    ? modelData[control.textRole] : modelData)
                : modelData
            color: option.highlighted
                ? (control.colors ? control.colors.appAccentText : "#111820")
                : control.textColor
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            font: control.font
        }

        background: Rectangle {
            color: option.highlighted
                ? control.accentColor
                : option.hovered ? control.hoverColor : "transparent"
            radius: 5
        }

        onClicked: {
            control.currentIndex = index
            if (control.editable)
                control.editText = option.contentItem.text
            control.popup.close()
            control.optionActivated(index)
        }
    }

    popup: Popup {
        y: control.height + 3
        width: control.width
        height: Math.min(contentItem.implicitHeight + 12, 360)
        padding: 6
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: control.colors
                ? control.colors.appSurfaceRaised : control.surfaceColor
            border.color: control.borderColor
            radius: 8
        }

        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }
        }
    }
}
