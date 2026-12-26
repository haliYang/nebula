import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    id: root

    property var blocks: []
    property bool darkTheme: true
    property color backgroundColor: darkTheme ? "#0f161f" : "#ffffff"
    property color backgroundBaseColor: darkTheme ? "#081018" : "#f5f7fa"
    property string backgroundImageSource: ""
    property real backgroundImageOpacity: 1.0
    property color foregroundColor: darkTheme ? "#dce5f0" : "#273142"
    property color mutedColor: darkTheme ? "#8fa1b7" : "#64748b"
    property color accentColor: darkTheme ? "#7dd3fc" : "#0369a1"
    property color selectionColor: darkTheme ? "#245777" : "#b9dcff"
    property color borderColor: darkTheme ? "#2b3b4d" : "#d8e0ea"
    property color codeSurfaceColor: darkTheme ? "#111827" : "#f4f7fb"
    property color codeTextColor: darkTheme ? "#f9a8d4" : "#9d174d"
    property color successColor: darkTheme ? "#86efac" : "#15803d"
    property color errorColor: darkTheme ? "#fda4af" : "#be123c"
    property string sansFamily: "Microsoft YaHei UI"
    property string monoFamily: "Consolas"
    property int bodyPixelSize: 14
    property int codePixelSize: 13
    property int radiusCard: 8
    property real scrollRatio: 0
    property int scrollSerial: 0
    property real zoomFactor: 1.0

    signal scrollRatioReported(real ratio)

    readonly property var themeMap: ({
        appText: foregroundColor,
        appTextMuted: mutedColor,
        appAccent: accentColor,
        appSuccess: successColor,
        appError: errorColor,
        appBorder: borderColor,
        appCodeSurface: codeSurfaceColor,
        appCodeText: codeTextColor,
        appSelection: selectionColor
    })

    onScrollSerialChanged: {
        Qt.callLater(root.syncScrollPosition)
    }
    onZoomFactorChanged: {
        Qt.callLater(root.syncScrollPosition)
    }

    function syncScrollPosition() {
        var maximum = Math.max(
            0, viewport.contentHeight - viewport.height)
        viewport.contentY =
            maximum * Math.max(0, Math.min(1, scrollRatio))
    }

    function reportScrollPosition() {
        var maximum = Math.max(
            0, viewport.contentHeight - viewport.height)
        if (maximum > 0) {
            root.scrollRatioReported(
                Math.max(0, Math.min(1, viewport.contentY / maximum)))
        }
    }

    Rectangle {
        anchors.fill: parent
        color: root.backgroundBaseColor
    }

    Image {
        anchors.fill: parent
        source: root.backgroundImageSource
        fillMode: Image.PreserveAspectCrop
        opacity: root.backgroundImageOpacity
        asynchronous: true
        cache: false
        smooth: true
        visible: source.toString().length > 0
    }

    Rectangle {
        anchors.fill: parent
        color: root.backgroundColor
    }

    Flickable {
        id: viewport
        objectName: "markdownViewport"
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: contentBody.height * root.zoomFactor
        boundsBehavior: Flickable.StopAtBounds

        onContentYChanged: {
            if (moving || flicking || verticalScrollBar.pressed) {
                root.reportScrollPosition()
            }
        }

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

        Item {
            id: contentBody
            width: viewport.width / root.zoomFactor
            height: markdownContent.height + 36
            scale: root.zoomFactor
            transformOrigin: Item.TopLeft

            MarkdownContentView {
                id: markdownContent
                objectName: "markdownContent"
                x: Math.max(18, (parent.width - width) / 2)
                y: 0
                width: Math.min(parent.width - 36, 1100)
                blocks: root.blocks
                progressiveBlockLoading: true
                themeColors: root.themeMap
                sansFamily: root.sansFamily
                monoFamily: root.monoFamily
                bodyPixelSize: root.bodyPixelSize
                codePixelSize: root.codePixelSize
                cardRadius: root.radiusCard
                onLinkActivated:
                    markdownEditor.openPreviewLink(link)
                onCopyRequested:
                    markdownEditor.copyPreviewText(text)
                onTaskToggleRequested:
                    markdownEditor.togglePreviewTask(taskIndex)
                onBlockLoadingFinished:
                    Qt.callLater(root.syncScrollPosition)
            }
        }
    }
}
