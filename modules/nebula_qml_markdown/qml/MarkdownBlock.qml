import QtQuick 2.15
import QtQuick.Controls 2.15

Column {
    id: root

    property var entry: ({})
    property var themeColors: ({})
    property string sansFamily: "Microsoft YaHei UI"
    property string monoFamily: "Consolas"
    property int bodyPixelSize: 14
    property int codePixelSize: 13
    property int cardRadius: 8
    property color textColor: "#E8EDF5"
    property color mutedColor: "#929CAD"
    property color accentColor: "#84B4FF"
    property color successColor: "#76D7B3"
    property color errorColor: "#FFAAA8"
    property color borderColor: "#3B4452"
    property color codeSurfaceColor: "#0B0F14"
    property color codeTextColor: "#D8E1EF"
    property color selectionColor: "#4069A6"
    property bool linkEnabled: true

    signal linkActivated(string link)
    signal copyRequested(string text)
    signal taskToggleRequested(int taskIndex)

    width: parent ? parent.width : implicitWidth
    spacing: 6

    function textAlignment(value) {
        if (value === "center")
            return Text.AlignHCenter
        if (value === "right")
            return Text.AlignRight
        return Text.AlignLeft
    }

    function alertColor(kind) {
        if (kind === "tip")
            return root.successColor
        if (kind === "warning" || kind === "caution")
            return root.errorColor
        return root.accentColor
    }

    TextArea {
        visible: entry.type === "paragraph"
        width: parent.width
        height: contentHeight + 2
        text: entry.html || ""
        textFormat: TextEdit.RichText
        color: root.textColor
        wrapMode: TextEdit.Wrap
        readOnly: true
        selectByMouse: true
        selectByKeyboard: true
        padding: 0
        selectionColor: root.selectionColor
        font.family: root.sansFamily
        font.pixelSize: root.bodyPixelSize
        background: Item {}
        onLinkActivated: {
            if (root.linkEnabled)
                root.linkActivated(link)
        }
    }

    Item {
        id: headingBlock
        visible: entry.type === "heading"
        width: root.width
        objectName: "MarkdownHeadingBlock"
        readonly property real topInset:
            entry.level === 1 ? 4
                : (entry.level === 2 ? 6 : 5)
        readonly property real bottomInset:
            entry.level === 1 ? 8
                : (entry.level === 2 ? 6 : 4)
        height: headingColumn.height + topInset + bottomInset

        Column {
            id: headingColumn
            y: headingBlock.topInset
            width: parent.width
            spacing: 5

            TextArea {
                objectName: entry.headingIndex !== undefined
                    ? "markdownHeading" + entry.headingIndex : ""
                width: parent.width
                height: contentHeight + 4
                text: entry.html || ""
                textFormat: TextEdit.RichText
                color: (entry.level || 6) <= 2
                    ? root.accentColor : root.textColor
                wrapMode: TextEdit.Wrap
                readOnly: true
                selectByMouse: true
                selectByKeyboard: true
                padding: 0
                selectionColor: root.selectionColor
                font.family: root.sansFamily
                font.pixelSize: {
                    if (entry.level === 1)
                        return root.bodyPixelSize + 8
                    if (entry.level === 2)
                        return root.bodyPixelSize + 4
                    if (entry.level === 3)
                        return root.bodyPixelSize + 1
                    return root.bodyPixelSize
                }
                font.bold: true
                background: Item {}
            }

            Rectangle {
                visible: entry.level === 1
                width: parent.width
                height: 1
                color: root.borderColor
            }
        }
    }

    Column {
        visible: entry.type === "list"
        width: parent.width
        spacing: 4

        Repeater {
            model: entry.items || []

            delegate: Item {
                id: listRow
                width: root.width
                height: Math.max(listMarker.contentHeight,
                                 listText.contentHeight) + 3

                Text {
                    id: listMarker
                    objectName: "MarkdownListMarker"
                    x: (modelData.level || 0) * 18
                    readonly property real slotWidth:
                        Math.max(12, Math.ceil(implicitWidth) + 4)
                    width: slotWidth
                    text: modelData.marker || "•"
                    color: modelData.task
                        ? (modelData.checked
                            ? root.successColor : root.accentColor)
                        : root.accentColor
                    font.family: root.sansFamily
                    font.pixelSize: root.bodyPixelSize
                    font.bold: modelData.task

                    MouseArea {
                        anchors.fill: parent
                        enabled: modelData.task
                        cursorShape: modelData.task
                            ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: {
                            if (modelData.task)
                                root.taskToggleRequested(modelData.taskIndex)
                        }
                    }
                }

                TextArea {
                    id: listText
                    objectName: "MarkdownListText"
                    x: listMarker.x + listMarker.slotWidth
                    width: listRow.width - x
                    height: contentHeight + 2
                    text: modelData.html || ""
                    textFormat: TextEdit.RichText
                    color: root.textColor
                    wrapMode: TextEdit.Wrap
                    readOnly: true
                    selectByMouse: true
                    selectByKeyboard: true
                    padding: 0
                    selectionColor: root.selectionColor
                    font.family: root.sansFamily
                    font.pixelSize: root.bodyPixelSize
                    background: Item {}
                    onLinkActivated: {
                        if (root.linkEnabled)
                            root.linkActivated(link)
                    }
                }
            }
        }
    }

    Rectangle {
        visible: entry.type === "quote"
        width: parent.width
        height: quoteText.height + 18
        radius: Math.max(4, root.cardRadius - 3)
        color: Qt.rgba(root.codeSurfaceColor.r,
                       root.codeSurfaceColor.g,
                       root.codeSurfaceColor.b, 0.58)
        border.color: root.borderColor
        border.width: 1

        Rectangle {
            width: 3
            height: parent.height - 12
            x: 1
            y: 6
            radius: 2
            color: root.accentColor
        }

        TextArea {
            id: quoteText
            x: 13
            y: 8
            width: parent.width - 24
            height: contentHeight + 2
            text: entry.html || ""
            textFormat: TextEdit.RichText
            color: root.mutedColor
            wrapMode: TextEdit.Wrap
            readOnly: true
            selectByMouse: true
            selectByKeyboard: true
            padding: 0
            selectionColor: root.selectionColor
            font.family: root.sansFamily
            font.pixelSize: root.bodyPixelSize
            background: Item {}
            onLinkActivated: {
                if (root.linkEnabled)
                    root.linkActivated(link)
            }
        }
    }

    Rectangle {
        id: alertCard
        visible: entry.type === "alert"
        width: parent.width
        height: alertColumn.height + 20
        radius: Math.max(4, root.cardRadius - 3)
        color: Qt.rgba(alertColor(entry.alertKind).r,
                       alertColor(entry.alertKind).g,
                       alertColor(entry.alertKind).b, 0.10)
        border.color: Qt.rgba(alertColor(entry.alertKind).r,
                              alertColor(entry.alertKind).g,
                              alertColor(entry.alertKind).b, 0.42)
        border.width: 1

        Rectangle {
            width: 3
            height: parent.height - 12
            x: 1
            y: 6
            radius: 2
            color: alertColor(entry.alertKind)
        }

        Column {
            id: alertColumn
            x: 13
            y: 10
            width: parent.width - 24
            spacing: 5

            Row {
                spacing: 7
                Rectangle {
                    width: 16
                    height: 16
                    radius: 8
                    color: "transparent"
                    border.color: alertColor(root.entry.alertKind)
                    Text {
                        anchors.centerIn: parent
                        text: root.entry.icon || "!"
                        color: alertColor(root.entry.alertKind)
                        font.family: root.sansFamily
                        font.pixelSize: 10
                        font.bold: true
                    }
                }
                Text {
                    text: root.entry.title || "提示"
                    color: alertColor(root.entry.alertKind)
                    font.family: root.sansFamily
                    font.pixelSize: root.bodyPixelSize
                    font.bold: true
                }
            }

            TextArea {
                width: parent.width
                height: contentHeight + 2
                text: root.entry.html || ""
                textFormat: TextEdit.RichText
                color: root.textColor
                wrapMode: TextEdit.Wrap
                readOnly: true
                selectByMouse: true
                selectByKeyboard: true
                padding: 0
                selectionColor: root.selectionColor
                font.family: root.sansFamily
                font.pixelSize: root.bodyPixelSize
                background: Item {}
                onLinkActivated: {
                    if (root.linkEnabled)
                        root.linkActivated(link)
                }
            }
        }
    }

    Rectangle {
        id: formulaCard
        visible: entry.type === "math"
        width: parent.width
        height: formulaVector.visible
            ? formulaVector.height + 51 : mathText.height + 44
        radius: Math.max(4, root.cardRadius - 3)
        color: root.codeSurfaceColor
        border.color: root.borderColor
        border.width: 1
        readonly property bool hasVectorFormula:
            (entry.formulaSvgLight || "").length > 0
            && (entry.formulaSvgDark || "").length > 0
        readonly property bool darkSurface:
            root.codeSurfaceColor.r
                + root.codeSurfaceColor.g
                + root.codeSurfaceColor.b < 1.45
        readonly property real formulaScale:
            Number(entry.formulaWidth) > 0
                ? Math.min(
                    1, (width - 28) / Number(entry.formulaWidth))
                : 1

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 14
            anchors.top: parent.top
            anchors.topMargin: 11
            text: formulaCard.hasVectorFormula
                ? "公式 · 原生矢量排版" : "公式"
            color: root.mutedColor
            font.family: root.sansFamily
            font.pixelSize: Math.max(9, root.bodyPixelSize - 3)
        }

        TextArea {
            id: mathText
            x: 14
            y: 32
            width: parent.width - 28
            height: contentHeight + 2
            text: entry.formulaDisplay || entry.formula || ""
            visible: !formulaCard.hasVectorFormula
            color: root.accentColor
            wrapMode: TextEdit.WrapAnywhere
            readOnly: true
            selectByMouse: true
            selectByKeyboard: true
            padding: 0
            selectionColor: root.selectionColor
            font.family: root.monoFamily
            font.pixelSize: root.codePixelSize
            background: Item {}
        }

        Image {
            id: formulaVector
            visible: formulaCard.hasVectorFormula
            x: Math.max(14, (parent.width - width) / 2)
            y: 35
            width: Math.max(
                1, Number(root.entry.formulaWidth)
                    * parent.formulaScale)
            height: Math.max(
                1, Number(root.entry.formulaHeight)
                    * parent.formulaScale)
            source: parent.hasVectorFormula
                ? "data:image/svg+xml;base64,"
                    + (parent.darkSurface
                        ? root.entry.formulaSvgDark
                        : root.entry.formulaSvgLight)
                : ""
            sourceSize.width: Math.max(1, Math.ceil(width * 2))
            sourceSize.height: Math.max(1, Math.ceil(height * 2))
            fillMode: Image.PreserveAspectFit
            asynchronous: false
            cache: false
            smooth: true
        }
    }

    MarkdownCodeBlock {
        visible: entry.type === "code"
        width: root.width
        entry: root.entry
        sansFamily: root.sansFamily
        monoFamily: root.monoFamily
        codePixelSize: root.codePixelSize
        cardRadius: root.cardRadius
        textColor: root.textColor
        mutedColor: root.mutedColor
        borderColor: root.borderColor
        codeSurfaceColor: root.codeSurfaceColor
        codeTextColor: root.codeTextColor
        accentColor: root.accentColor
        selectionColor: root.selectionColor
        onCopyRequested: root.copyRequested(text)
    }

    MarkdownDiagramBlock {
        visible: entry.type === "diagram"
        width: root.width
        entry: root.entry
        sansFamily: root.sansFamily
        monoFamily: root.monoFamily
        codePixelSize: root.codePixelSize
        cardRadius: root.cardRadius
        textColor: root.textColor
        mutedColor: root.mutedColor
        borderColor: root.borderColor
        codeSurfaceColor: root.codeSurfaceColor
        accentColor: root.accentColor
        selectionColor: root.selectionColor
        onCopyRequested: root.copyRequested(text)
    }

    MarkdownChartBlock {
        visible: entry.type === "chart"
        width: root.width
        entry: root.entry
        sansFamily: root.sansFamily
        monoFamily: root.monoFamily
        codePixelSize: root.codePixelSize
        cardRadius: root.cardRadius
        textColor: root.textColor
        mutedColor: root.mutedColor
        borderColor: root.borderColor
        codeSurfaceColor: root.codeSurfaceColor
        accentColor: root.accentColor
        onCopyRequested: root.copyRequested(text)
    }

    MarkdownTableBlock {
        visible: entry.type === "table"
        width: root.width
        entry: root.entry
        sansFamily: root.sansFamily
        bodyPixelSize: root.bodyPixelSize
        textColor: root.textColor
        mutedColor: root.mutedColor
        accentColor: root.accentColor
        borderColor: root.borderColor
        selectionColor: root.selectionColor
        alignmentResolver: root.textAlignment
        onLinkActivated: root.linkActivated(link)
    }

    Column {
        visible: entry.type === "image"
        width: parent.width
        spacing: 5

        Image {
            width: parent.width
            height: implicitWidth > 0
                ? Math.min(parent.width * implicitHeight / implicitWidth, 1600)
                : Math.min(180, parent.width)
            source: entry.source || ""
            sourceSize.width: Math.min(
                2048, Math.max(1, Math.round(width * 2)))
            asynchronous: true
            cache: true
            smooth: true
            fillMode: Image.PreserveAspectFit
            visible: status === Image.Ready
        }

        Text {
            visible: text.length > 0
            width: parent.width
            text: entry.caption || ""
            color: root.mutedColor
            wrapMode: Text.Wrap
            font.family: root.sansFamily
            font.pixelSize: Math.max(10, root.bodyPixelSize - 2)
        }
    }

    Item {
        visible: entry.type === "rule"
        width: parent.width
        height: 12

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: 1
            color: root.borderColor
        }
    }
}
