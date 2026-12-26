import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

Item {
    id: root
    objectName: "ImageViewer"

    property url imageSource
    property string fileName: ""
    property bool animatedImage: false
    property bool darkTheme: true
    property color backgroundColor: darkTheme ? "#111820" : "#f7f9fc"
    property color surfaceColor: darkTheme ? "#181d24" : "#ffffff"
    property color foregroundColor: darkTheme ? "#e8edf5" : "#1f2937"
    property color mutedColor: darkTheme ? "#9aa7b8" : "#64748b"
    property color accentColor: darkTheme ? "#84b4ff" : "#2563eb"
    property color borderColor: darkTheme ? "#344052" : "#d8dee8"
    property real zoomScale: 1
    property bool fitMode: true
    property int rotationAngle: 0

    readonly property int normalizedRotation:
        ((rotationAngle % 360) + 360) % 360
    readonly property bool rotatedSideways:
        normalizedRotation === 90 || normalizedRotation === 270
    readonly property real rawSourceWidth:
        animatedImage ? animatedContent.sourceSize.width
                      : imageContent.sourceSize.width
    readonly property real rawSourceHeight:
        animatedImage ? animatedContent.sourceSize.height
                      : imageContent.sourceSize.height
    readonly property real fitScale: {
        if (rawSourceWidth <= 0 || rawSourceHeight <= 0) {
            return 1
        }
        const width = rotatedSideways ? rawSourceHeight : rawSourceWidth
        const height = rotatedSideways ? rawSourceWidth : rawSourceHeight
        const availableWidth = Math.max(1, viewport.width - 64)
        const availableHeight = Math.max(1, viewport.height - 64)
        return Math.max(
            0.02, Math.min(availableWidth / width,
                           availableHeight / height))
    }
    readonly property real effectiveScale:
        fitMode ? fitScale : zoomScale
    readonly property real renderedWidth:
        Math.max(1, rawSourceWidth * effectiveScale)
    readonly property real renderedHeight:
        Math.max(1, rawSourceHeight * effectiveScale)
    readonly property real canvasWidth:
        (rotatedSideways ? renderedHeight : renderedWidth) + 64
    readonly property real canvasHeight:
        (rotatedSideways ? renderedWidth : renderedHeight) + 64
    readonly property int activeStatus:
        animatedImage ? animatedContent.status : imageContent.status

    function clamp(value, minimum, maximum) {
        return Math.max(minimum, Math.min(maximum, value))
    }

    function centerImage() {
        viewport.contentX =
            Math.max(0, (viewport.contentWidth - viewport.width) / 2)
        viewport.contentY =
            Math.max(0, (viewport.contentHeight - viewport.height) / 2)
    }

    function scheduleCenter() {
        Qt.callLater(root.centerImage)
    }

    function fitToWindow() {
        fitMode = true
        scheduleCenter()
    }

    function showActualSize() {
        fitMode = false
        zoomScale = 1
        scheduleCenter()
    }

    function zoomBy(factor) {
        const base = effectiveScale
        fitMode = false
        zoomScale = clamp(base * factor, 0.02, 16)
        scheduleCenter()
    }

    function rotateBy(degrees) {
        rotationAngle = (rotationAngle + degrees) % 360
        scheduleCenter()
    }

    onImageSourceChanged: {
        fitMode = true
        zoomScale = 1
        rotationAngle = 0
        Qt.callLater(root.centerImage)
    }
    onWidthChanged: if (fitMode) scheduleCenter()
    onHeightChanged: if (fitMode) scheduleCenter()

    component ViewerButton: Button {
        id: control

        implicitHeight: 28
        implicitWidth: Math.max(32, contentText.implicitWidth + 16)
        padding: 0
        hoverEnabled: true

        contentItem: Text {
            id: contentText
            text: control.text
            color: control.enabled
                ? root.foregroundColor : root.mutedColor
            font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: control.down
                ? Qt.rgba(root.accentColor.r,
                          root.accentColor.g,
                          root.accentColor.b, 0.28)
                : (control.hovered
                   ? Qt.rgba(root.foregroundColor.r,
                             root.foregroundColor.g,
                             root.foregroundColor.b, 0.1)
                   : "transparent")
            border.width: control.visualFocus ? 1 : 0
            border.color: root.accentColor
        }
        ToolTip.visible: hovered
        ToolTip.delay: 500
        ToolTip.text: control.text
    }

    Rectangle {
        anchors.fill: parent
        color: root.backgroundColor
    }

    Rectangle {
        id: toolbar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 44
        color: root.surfaceColor
        border.width: 1
        border.color: root.borderColor

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 5

            Label {
                Layout.fillWidth: true
                Layout.minimumWidth: 80
                text: root.fileName
                color: root.foregroundColor
                elide: Text.ElideMiddle
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }

            Label {
                visible: root.width >= 620
                text: root.rawSourceWidth > 0
                    ? Math.round(root.rawSourceWidth) + " × "
                      + Math.round(root.rawSourceHeight)
                    : ""
                color: root.mutedColor
                font.pixelSize: 12
            }

            Label {
                text: Math.round(root.effectiveScale * 100) + "%"
                color: root.accentColor
                font.pixelSize: 12
            }

            ViewerButton {
                text: "−"
                ToolTip.text: qsTr("缩小")
                onClicked: root.zoomBy(1 / 1.2)
            }
            ViewerButton {
                text: qsTr("适应")
                ToolTip.text: qsTr("适应窗口")
                onClicked: root.fitToWindow()
            }
            ViewerButton {
                text: "1:1"
                ToolTip.text: qsTr("原始大小")
                onClicked: root.showActualSize()
            }
            ViewerButton {
                text: "＋"
                ToolTip.text: qsTr("放大")
                onClicked: root.zoomBy(1.2)
            }
            ViewerButton {
                text: "↶"
                ToolTip.text: qsTr("向左旋转")
                onClicked: root.rotateBy(-90)
            }
            ViewerButton {
                text: "↷"
                ToolTip.text: qsTr("向右旋转")
                onClicked: root.rotateBy(90)
            }
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: toolbar.bottom
        anchors.bottom: parent.bottom
        color: root.backgroundColor

        Canvas {
            anchors.fill: parent
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const context = getContext("2d")
                context.fillStyle = root.darkTheme
                    ? "#10161e" : "#f2f5f9"
                context.fillRect(0, 0, width, height)
                context.fillStyle = root.darkTheme
                    ? "#151d27" : "#e8edf3"
                const tile = 20
                for (let y = 0; y < height; y += tile) {
                    for (let x = 0; x < width; x += tile) {
                        if (((x / tile) + (y / tile)) % 2 === 0) {
                            context.fillRect(x, y, tile, tile)
                        }
                    }
                }
            }
        }

        Flickable {
            id: viewport
            objectName: "imageViewport"
            anchors.fill: parent
            clip: true
            interactive: false
            boundsBehavior: Flickable.StopAtBounds
            contentWidth: Math.max(width, root.canvasWidth)
            contentHeight: Math.max(height, root.canvasHeight)

            Item {
                width: viewport.contentWidth
                height: viewport.contentHeight

                Image {
                    id: imageContent
                    objectName: "imageContent"
                    anchors.centerIn: parent
                    visible: !root.animatedImage
                    source: root.imageSource
                    asynchronous: true
                    cache: false
                    smooth: true
                    mipmap: true
                    fillMode: Image.PreserveAspectFit
                    width: root.renderedWidth
                    height: root.renderedHeight
                    rotation: root.rotationAngle
                    transformOrigin: Item.Center
                }

                AnimatedImage {
                    id: animatedContent
                    objectName: "animatedImageContent"
                    anchors.centerIn: parent
                    visible: root.animatedImage
                    source: root.imageSource
                    asynchronous: true
                    cache: false
                    smooth: true
                    fillMode: Image.PreserveAspectFit
                    width: root.renderedWidth
                    height: root.renderedHeight
                    rotation: root.rotationAngle
                    transformOrigin: Item.Center
                }
            }

        }

        MouseArea {
            id: imagePanArea
            objectName: "imagePanArea"
            anchors.fill: viewport
            acceptedButtons: Qt.LeftButton
            preventStealing: true
            cursorShape: pressed
                ? Qt.ClosedHandCursor : Qt.OpenHandCursor

            property point pressPoint
            property real pressContentX: 0
            property real pressContentY: 0

            onPressed: {
                pressPoint = Qt.point(mouse.x, mouse.y)
                pressContentX = viewport.contentX
                pressContentY = viewport.contentY
            }
            onPositionChanged: {
                if (!pressed) {
                    return
                }
                const maximumX =
                    Math.max(0, viewport.contentWidth - viewport.width)
                const maximumY =
                    Math.max(0, viewport.contentHeight - viewport.height)
                viewport.contentX = root.clamp(
                    pressContentX - (mouse.x - pressPoint.x),
                    0, maximumX)
                viewport.contentY = root.clamp(
                    pressContentY - (mouse.y - pressPoint.y),
                    0, maximumY)
            }
            onDoubleClicked: {
                if (root.fitMode) {
                    root.showActualSize()
                } else {
                    root.fitToWindow()
                }
            }
            onWheel: {
                const delta = wheel.angleDelta.y
                    || wheel.angleDelta.x
                if (delta !== 0) {
                    root.zoomBy(delta > 0 ? 1.15 : 1 / 1.15)
                }
                wheel.accepted = true
            }
        }

        BusyIndicator {
            anchors.centerIn: parent
            running: root.activeStatus === Image.Loading
            visible: running
        }

        Column {
            anchors.centerIn: parent
            spacing: 8
            visible: root.activeStatus === Image.Error

            Label {
                text: qsTr("无法显示这张图片")
                color: root.foregroundColor
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Label {
                text: qsTr("文件可能已损坏，或当前 Qt 构建不支持该格式。")
                color: root.mutedColor
                font.pixelSize: 12
            }
        }
    }
}
