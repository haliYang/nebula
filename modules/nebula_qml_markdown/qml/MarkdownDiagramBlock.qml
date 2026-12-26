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
    property color accentColor: "#84B4FF"
    property color selectionColor: "#4069A6"

    signal copyRequested(string text)

    readonly property bool mindmap:
        entry.diagramType === "mindmap"
    readonly property string direction:
        entry.direction || "TD"
    readonly property var geometryData: buildGeometry()
    readonly property real fitScale:
        geometryData.width > 0
            ? Math.min(1, Math.max(0.2, width / geometryData.width))
            : 1

    height: toolbar.height + diagramViewport.height
    radius: Math.max(4, cardRadius - 3)
    color: codeSurfaceColor
    border.color: borderColor
    border.width: 1
    clip: true

    onAccentColorChanged: diagramCanvas.requestPaint()
    onBorderColorChanged: diagramCanvas.requestPaint()
    onMutedColorChanged: diagramCanvas.requestPaint()
    onCodeSurfaceColorChanged: diagramCanvas.requestPaint()

    function buildGeometry() {
        var sourceNodes = entry.nodes || []
        var result = {
            width: 1,
            height: 1,
            nodes: [],
            edges: entry.edges || []
        }
        if (mindmap) {
            result.width = Number(entry.canvasWidth) || 1
            result.height = Number(entry.canvasHeight) || 1
            for (var m = 0; m < sourceNodes.length; ++m) {
                var item = sourceNodes[m]
                result.nodes.push({
                    id: item.id,
                    label: item.label || item.id || "",
                    shape: item.shape || "round",
                    level: item.level || 0,
                    x: Number(item.x) || 0,
                    y: Number(item.y) || 0,
                    width: Number(item.width) || 176,
                    height: Number(item.height) || 40
                })
            }
            return result
        }

        var nodeWidth = 140
        var nodeHeight = 44
        var gapX = 30
        var gapY = 48
        var margin = 24
        var layers = {}
        var maximumLevel = 0
        var maximumCount = 0
        for (var n = 0; n < sourceNodes.length; ++n) {
            var level = Number(sourceNodes[n].level) || 0
            if (!layers[level])
                layers[level] = []
            layers[level].push(sourceNodes[n])
            maximumLevel = Math.max(maximumLevel, level)
            maximumCount = Math.max(
                maximumCount, layers[level].length)
        }
        var horizontal = direction === "LR"
        var baseWidth = horizontal
            ? margin * 2 + (maximumLevel + 1) * nodeWidth
                + maximumLevel * gapX
            : margin * 2 + maximumCount * nodeWidth
                + Math.max(0, maximumCount - 1) * gapX
        var baseHeight = horizontal
            ? margin * 2 + maximumCount * nodeHeight
                + Math.max(0, maximumCount - 1) * gapY
            : margin * 2 + (maximumLevel + 1) * nodeHeight
                + maximumLevel * gapY
        result.width = baseWidth
        result.height = baseHeight

        for (var currentLevel = 0;
             currentLevel <= maximumLevel; ++currentLevel) {
            var layer = layers[currentLevel] || []
            for (var order = 0; order < layer.length; ++order) {
                var source = layer[order]
                var x
                var y
                if (horizontal) {
                    var columnHeight = layer.length * nodeHeight
                        + Math.max(0, layer.length - 1) * gapY
                    x = margin + currentLevel * (nodeWidth + gapX)
                    y = (baseHeight - columnHeight) / 2
                        + order * (nodeHeight + gapY)
                } else {
                    var rowWidth = layer.length * nodeWidth
                        + Math.max(0, layer.length - 1) * gapX
                    x = (baseWidth - rowWidth) / 2
                        + order * (nodeWidth + gapX)
                    y = margin + currentLevel * (nodeHeight + gapY)
                }
                result.nodes.push({
                    id: source.id,
                    label: source.label || source.id || "",
                    shape: source.shape || "rect",
                    level: currentLevel,
                    x: x,
                    y: y,
                    width: nodeWidth,
                    height: nodeHeight
                })
            }
        }
        return result
    }

    function findNode(id) {
        var nodes = geometryData.nodes || []
        for (var index = 0; index < nodes.length; ++index) {
            if (nodes[index].id === id)
                return nodes[index]
        }
        return null
    }

    function canvasColor(color) {
        function channel(value) {
            var hex = Math.round(value * 255).toString(16)
            return hex.length < 2 ? "0" + hex : hex
        }
        return "#" + channel(color.r)
            + channel(color.g) + channel(color.b)
    }

    function paintDiagram(context) {
        context.clearRect(0, 0, width, height)
        var edges = geometryData.edges || []
        context.lineWidth = 1.7
        context.lineCap = "round"
        context.lineJoin = "round"
        for (var index = 0; index < edges.length; ++index) {
            var edge = edges[index]
            var from = findNode(edge.from)
            var to = findNode(edge.to)
            if (!from || !to)
                continue

            var startX
            var startY
            var endX
            var endY
            var control1X
            var control1Y
            var control2X
            var control2Y
            if (mindmap || direction === "LR") {
                startX = from.x + from.width
                startY = from.y + from.height / 2
                endX = to.x
                endY = to.y + to.height / 2
                var bend = Math.max(24, (endX - startX) * 0.48)
                control1X = startX + bend
                control1Y = startY
                control2X = endX - bend
                control2Y = endY
            } else {
                startX = from.x + from.width / 2
                startY = from.y + from.height
                endX = to.x + to.width / 2
                endY = to.y
                var verticalBend = Math.max(
                    20, (endY - startY) * 0.48)
                control1X = startX
                control1Y = startY + verticalBend
                control2X = endX
                control2Y = endY - verticalBend
            }

            context.beginPath()
            context.moveTo(startX, startY)
            context.bezierCurveTo(
                control1X, control1Y, control2X, control2Y,
                endX, endY)
            context.setLineDash(
                edge.dashed ? [7, 5] : [])
            context.strokeStyle = canvasColor(mutedColor)
            context.globalAlpha = 0.78
            context.stroke()
            context.setLineDash([])
            context.globalAlpha = 1

            if (edge.arrow !== false) {
                var angle = Math.atan2(
                    endY - control2Y, endX - control2X)
                var size = 7
                context.beginPath()
                context.moveTo(endX, endY)
                context.lineTo(
                    endX - size * Math.cos(angle - Math.PI / 6),
                    endY - size * Math.sin(angle - Math.PI / 6))
                context.lineTo(
                    endX - size * Math.cos(angle + Math.PI / 6),
                    endY - size * Math.sin(angle + Math.PI / 6))
                context.closePath()
                context.fillStyle = canvasColor(mutedColor)
                context.fill()
            }

            if (edge.label && edge.label.length > 0) {
                var labelX = (startX + endX) / 2
                var labelY = (startY + endY) / 2 - 7
                context.font = Math.max(
                    10, codePixelSize - 1) + "px \"" + sansFamily + "\""
                var textWidth = context.measureText(edge.label).width
                context.fillStyle = canvasColor(codeSurfaceColor)
                context.globalAlpha = 0.94
                context.fillRect(
                    labelX - textWidth / 2 - 5,
                    labelY - 10, textWidth + 10, 18)
                context.globalAlpha = 1
                context.fillStyle = canvasColor(accentColor)
                context.textAlign = "center"
                context.textBaseline = "middle"
                context.fillText(edge.label, labelX, labelY - 1)
            }
        }
    }

    Rectangle {
        id: toolbar
        width: parent.width
        height: 32
        color: Qt.rgba(textColor.r, textColor.g, textColor.b, 0.055)

        Rectangle {
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            width: diagramLabel.width + 14
            height: 19
            radius: 4
            color: Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.11)

            Text {
                id: diagramLabel
                anchors.centerIn: parent
                text: root.entry.languageLabel
                    || (root.mindmap ? "原生思维导图" : "原生流程图")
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
    }

    Item {
        id: diagramViewport
        y: toolbar.height
        width: parent.width
        height: geometryData.height * root.fitScale
        clip: true

        Item {
            id: diagramCanvasHost
            width: geometryData.width
            height: geometryData.height
            scale: root.fitScale
            transformOrigin: Item.TopLeft

            Canvas {
                id: diagramCanvas
                anchors.fill: parent
                antialiasing: true
                renderStrategy: Canvas.Threaded
                onPaint: root.paintDiagram(getContext("2d"))
            }

            Repeater {
                model: root.geometryData.nodes

                Rectangle {
                    x: modelData.x
                    y: modelData.y
                    width: modelData.width
                    height: modelData.height
                    radius: modelData.shape === "decision"
                        ? Math.min(height / 2, 18)
                        : (modelData.shape === "circle" ? height / 2 : 8)
                    color: modelData.shape === "decision"
                        || modelData.shape === "hexagon"
                        ? Qt.rgba(root.accentColor.r,
                                  root.accentColor.g,
                                  root.accentColor.b, 0.14)
                        : Qt.rgba(root.codeSurfaceColor.r,
                                  root.codeSurfaceColor.g,
                                  root.codeSurfaceColor.b, 0.96)
                    border.width: modelData.level === 0
                        && root.mindmap ? 1.5 : 1.2
                    border.color: modelData.level === 0
                        && root.mindmap
                        ? root.accentColor
                        : Qt.rgba(root.accentColor.r,
                                  root.accentColor.g,
                                  root.accentColor.b, 0.58)

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 9
                        anchors.topMargin: 4
                        anchors.bottomMargin: 4
                        text: modelData.label
                        color: root.textColor
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        wrapMode: Text.Wrap
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        font.family: root.sansFamily
                        font.pixelSize: root.codePixelSize
                        font.bold: root.mindmap
                            && modelData.level === 0
                    }
                }
            }
        }
    }
}
