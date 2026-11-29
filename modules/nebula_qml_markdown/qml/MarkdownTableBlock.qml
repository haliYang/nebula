import QtQuick 2.15
import QtQuick.Controls 2.15

Column {
    id: root

    property var entry: ({})
    property string sansFamily: "Microsoft YaHei UI"
    property int bodyPixelSize: 14
    property color textColor: "#E8EDF5"
    property color mutedColor: "#929CAD"
    property color accentColor: "#84B4FF"
    property color borderColor: "#3B4452"
    property color selectionColor: "#4069A6"
    property var alignmentResolver: function(value) { return Text.AlignLeft }

    signal linkActivated(string link)

    spacing: 0

    Row {
        width: root.width

        Repeater {
            model: root.entry.headers || []

            Rectangle {
                width: root.width
                    / Math.max(1, root.entry.columns || 1)
                height: headerText.height + 18
                color: Qt.rgba(root.mutedColor.r,
                               root.mutedColor.g,
                               root.mutedColor.b, 0.13)
                border.color: root.borderColor
                border.width: 1

                TextArea {
                    id: headerText
                    x: 9
                    y: 8
                    width: parent.width - 18
                    height: contentHeight + 2
                    text: modelData
                    textFormat: TextEdit.RichText
                    color: root.textColor
                    horizontalAlignment: root.alignmentResolver(
                        (root.entry.aligns || [])[index] || "left")
                    wrapMode: TextEdit.Wrap
                    readOnly: true
                    selectByMouse: true
                    selectByKeyboard: true
                    padding: 0
                    selectionColor: root.selectionColor
                    font.family: root.sansFamily
                    font.pixelSize: root.bodyPixelSize
                    font.bold: true
                    background: Item {}
                    onLinkActivated: root.linkActivated(link)
                }
            }
        }
    }

    Repeater {
        model: root.entry.rows || []

        Row {
            width: root.width
            property var rowData: modelData
            property var rowCells: rowData.cells || []

            Repeater {
                model: parent.rowCells

                Rectangle {
                    width: root.width
                        / Math.max(1, root.entry.columns || 1)
                    height: rowText.height + 18
                    color: parent.rowData.index % 2 === 1
                        ? Qt.rgba(root.mutedColor.r,
                                  root.mutedColor.g,
                                  root.mutedColor.b, 0.045)
                        : "transparent"
                    border.color: root.borderColor
                    border.width: 1

                    TextArea {
                        id: rowText
                        x: 9
                        y: 8
                        width: parent.width - 18
                        height: contentHeight + 2
                        text: modelData
                        textFormat: TextEdit.RichText
                        color: root.textColor
                        horizontalAlignment: root.alignmentResolver(
                            (root.entry.aligns || [])[index] || "left")
                        wrapMode: TextEdit.Wrap
                        readOnly: true
                        selectByMouse: true
                        selectByKeyboard: true
                        padding: 0
                        selectionColor: root.selectionColor
                        font.family: root.sansFamily
                        font.pixelSize: root.bodyPixelSize
                        background: Item {}
                        onLinkActivated: root.linkActivated(link)
                    }
                }
            }
        }
    }
}
