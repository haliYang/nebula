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

    readonly property var columnWidths: calculateColumnWidths()

    spacing: 0

    function plainText(value) {
        var text = String(value || "")
        text = text.replace(/<[^>]*>/g, "")
        text = text.replace(/&nbsp;/g, " ")
        text = text.replace(/&amp;/g, "&")
        text = text.replace(/&lt;/g, "<")
        text = text.replace(/&gt;/g, ">")
        text = text.replace(/&#\d+;/g, "x")
        return text.trim()
    }

    function longestToken(value) {
        var matches = plainText(value).match(/[A-Za-z0-9_./+#-]+/g)
        var longest = 1
        if (matches) {
            for (var matchIndex = 0;
                 matchIndex < matches.length; ++matchIndex) {
                longest = Math.max(longest, matches[matchIndex].length)
            }
        }
        return longest
    }

    function calculateColumnWidths() {
        var columns = Math.max(1, Number(entry.columns) || 1)
        var weights = []
        var minimums = []
        for (var column = 0; column < columns; ++column) {
            weights.push(6)
            minimums.push(48)
        }

        function inspect(value, column) {
            var text = plainText(value)
            weights[column] = Math.max(
                weights[column], Math.min(42, text.length + 2))
            var tokenMinimum = Math.min(
                98,
                Math.max(
                    48,
                    longestToken(value) * bodyPixelSize * 0.62 + 18))
            minimums[column] = Math.max(
                minimums[column], tokenMinimum)
        }

        var headers = entry.headers || []
        for (var header = 0; header < headers.length; ++header)
            inspect(headers[header], header)
        var rows = entry.rows || []
        for (var row = 0; row < rows.length; ++row) {
            var cells = rows[row].cells || []
            for (var cell = 0; cell < cells.length; ++cell)
                inspect(cells[cell], cell)
        }

        var width = Math.max(1, Number(root.width) || 1)
        var minimumTotal = 0
        var weightTotal = 0
        for (var item = 0; item < columns; ++item) {
            minimumTotal += minimums[item]
            weightTotal += weights[item]
        }
        if (minimumTotal >= width) {
            var scaledMinimums = []
            for (var scaled = 0; scaled < columns; ++scaled)
                scaledMinimums.push(width * minimums[scaled]
                                    / minimumTotal)
            return scaledMinimums
        }
        var remaining = width - minimumTotal
        var widths = []
        for (var result = 0; result < columns; ++result) {
            widths.push(
                minimums[result]
                + remaining * weights[result] / weightTotal)
        }
        return widths
    }

    function widthForColumn(column) {
        if (column >= 0 && column < columnWidths.length)
            return columnWidths[column]
        return root.width
            / Math.max(1, root.entry.columns || 1)
    }

    Row {
        id: headerRow
        width: root.width
        height: uniformRowHeight
        objectName: "MarkdownTableHeaderRow"
        property real uniformRowHeight: bodyPixelSize + 20

        function refreshRowHeight() {
            var maximum = bodyPixelSize + 20
            for (var cellIndex = 0;
                 cellIndex < headerCells.count; ++cellIndex) {
                var cell = headerCells.itemAt(cellIndex)
                if (cell) {
                    maximum = Math.max(
                        maximum, cell.preferredHeight)
                }
            }
            uniformRowHeight = Math.ceil(maximum)
        }

        Component.onCompleted:
            Qt.callLater(headerRow.refreshRowHeight)
        onWidthChanged:
            Qt.callLater(headerRow.refreshRowHeight)

        Repeater {
            id: headerCells
            model: root.entry.headers || []
            onCountChanged:
                Qt.callLater(headerRow.refreshRowHeight)

            Rectangle {
                objectName: "MarkdownTableCell"
                width: root.widthForColumn(index)
                height: headerRow.uniformRowHeight
                readonly property real preferredHeight:
                    headerText.contentHeight + 18
                color: Qt.rgba(root.mutedColor.r,
                               root.mutedColor.g,
                               root.mutedColor.b, 0.13)
                border.color: root.borderColor
                border.width: 1
                onPreferredHeightChanged:
                    headerRow.refreshRowHeight()

                TextArea {
                    id: headerText
                    x: 7
                    y: 8
                    width: parent.width - 14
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
            id: dataRow
            width: root.width
            height: uniformRowHeight
            objectName: "MarkdownTableDataRow"
            property var rowData: modelData
            property var rowCells: rowData.cells || []
            property real uniformRowHeight: root.bodyPixelSize + 20

            function refreshRowHeight() {
                var maximum = root.bodyPixelSize + 20
                for (var cellIndex = 0;
                     cellIndex < cellRepeater.count; ++cellIndex) {
                    var cell = cellRepeater.itemAt(cellIndex)
                    if (cell) {
                        maximum = Math.max(
                            maximum, cell.preferredHeight)
                    }
                }
                uniformRowHeight = Math.ceil(maximum)
            }

            Component.onCompleted:
                Qt.callLater(dataRow.refreshRowHeight)
            onWidthChanged:
                Qt.callLater(dataRow.refreshRowHeight)

            Repeater {
                id: cellRepeater
                model: parent.rowCells
                onCountChanged:
                    Qt.callLater(dataRow.refreshRowHeight)

                Rectangle {
                    objectName: "MarkdownTableCell"
                    width: root.widthForColumn(index)
                    height: dataRow.uniformRowHeight
                    readonly property real preferredHeight:
                        rowText.contentHeight + 18
                    color: parent.rowData.index % 2 === 1
                        ? Qt.rgba(root.mutedColor.r,
                                  root.mutedColor.g,
                                  root.mutedColor.b, 0.045)
                        : "transparent"
                    border.color: root.borderColor
                    border.width: 1
                    onPreferredHeightChanged:
                        dataRow.refreshRowHeight()

                    TextArea {
                        id: rowText
                        x: 7
                        y: 8
                        width: parent.width - 14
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
