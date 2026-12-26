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

    signal copyRequested(string text)

    readonly property int plotHeight:
        Math.max(180, Number(entry.chartHeight) || 320)

    height: toolbar.height + plotHeight
    radius: Math.max(4, cardRadius - 3)
    color: codeSurfaceColor
    border.color: borderColor
    border.width: 1
    clip: true

    onAccentColorChanged: chartCanvas.requestPaint()
    onTextColorChanged: chartCanvas.requestPaint()
    onMutedColorChanged: chartCanvas.requestPaint()
    onBorderColorChanged: chartCanvas.requestPaint()
    onCodeSurfaceColorChanged: chartCanvas.requestPaint()
    onWidthChanged: chartCanvas.requestPaint()

    function seriesColor(index) {
        var palette = [
            canvasColor(accentColor),
            "#34d399",
            "#f59e0b",
            "#c084fc",
            "#fb7185",
            "#38bdf8"
        ]
        return palette[index % palette.length]
    }

    function canvasColor(color) {
        function channel(value) {
            var hex = Math.round(value * 255).toString(16)
            return hex.length < 2 ? "0" + hex : hex
        }
        return "#" + channel(color.r)
            + channel(color.g) + channel(color.b)
    }

    function formatNumber(value) {
        var number = Number(value) || 0
        if (Math.abs(number) >= 1000000)
            return (number / 1000000).toFixed(1) + "M"
        if (Math.abs(number) >= 1000)
            return (number / 1000).toFixed(1) + "K"
        if (Math.abs(number - Math.round(number)) > 0.001)
            return number.toFixed(1)
        return String(Math.round(number))
    }

    function paintTitle(context, width, top) {
        if (!entry.chartTitle || entry.chartTitle.length === 0)
            return top
        context.fillStyle = canvasColor(textColor)
        context.font = "bold 14px \"" + sansFamily + "\""
        context.textAlign = "left"
        context.textBaseline = "middle"
        context.fillText(entry.chartTitle, 18, top)
        return top + 25
    }

    function paintLegend(context, series, width, y) {
        var x = 18
        context.font = "11px \"" + sansFamily + "\""
        context.textBaseline = "middle"
        context.textAlign = "left"
        for (var index = 0; index < series.length; ++index) {
            var name = series[index].name
                || (series[index].type === "line" ? "折线" : "柱状")
            var itemWidth = 18 + context.measureText(name).width + 14
            if (x + itemWidth > width - 12)
                break
            context.fillStyle = seriesColor(index)
            context.fillRect(x, y - 4, 10, 8)
            context.fillStyle = canvasColor(mutedColor)
            context.fillText(name, x + 15, y)
            x += itemWidth
        }
        return y + 18
    }

    function paintPie(context, width, height) {
        var series = (entry.series && entry.series[0])
            ? entry.series[0] : {}
        var points = series.data || []
        var total = 0
        for (var p = 0; p < points.length; ++p)
            total += Math.max(0, Number(points[p].value) || 0)
        if (total <= 0)
            return

        var top = 15
        top = paintTitle(context, width, top)
        var availableHeight = height - top - 16
        var legendWidth = width >= 430 ? Math.min(190, width * 0.36)
                                       : Math.min(145, width * 0.34)
        var pieAreaWidth = Math.max(120, width - legendWidth - 34)
        var radius = Math.max(
            36, Math.min(availableHeight, pieAreaWidth) * 0.38)
        var centerX = 18 + pieAreaWidth / 2
        var centerY = top + availableHeight / 2
        var start = -Math.PI / 2
        for (var index = 0; index < points.length; ++index) {
            var value = Math.max(0, Number(points[index].value) || 0)
            if (value <= 0)
                continue
            var angle = Math.PI * 2 * value / total
            context.beginPath()
            context.moveTo(centerX, centerY)
            context.arc(
                centerX, centerY, radius, start, start + angle)
            context.closePath()
            context.fillStyle = seriesColor(index)
            context.fill()
            start += angle
        }
        context.beginPath()
        context.arc(centerX, centerY, radius * 0.47, 0, Math.PI * 2)
        context.fillStyle = canvasColor(codeSurfaceColor)
        context.fill()
        context.fillStyle = canvasColor(textColor)
        context.textAlign = "center"
        context.textBaseline = "middle"
        context.font = "bold 13px \"" + sansFamily + "\""
        context.fillText(formatNumber(total), centerX, centerY - 6)
        context.fillStyle = canvasColor(mutedColor)
        context.font = "10px \"" + sansFamily + "\""
        context.fillText("总计", centerX, centerY + 11)

        var legendX = width - legendWidth - 8
        var legendY = top + 18
        context.textAlign = "left"
        context.textBaseline = "middle"
        context.font = "11px \"" + sansFamily + "\""
        for (var item = 0; item < points.length; ++item) {
            if (legendY > height - 14)
                break
            var amount = Math.max(
                0, Number(points[item].value) || 0)
            context.fillStyle = seriesColor(item)
            context.fillRect(legendX, legendY - 5, 10, 10)
            context.fillStyle = canvasColor(textColor)
            var label = (points[item].name || ("项目 " + (item + 1)))
                + "  " + Math.round(amount * 100 / total) + "%"
            context.fillText(label, legendX + 16, legendY)
            legendY += 21
        }
    }

    function paintCartesian(context, width, height) {
        var series = entry.series || []
        var categories = entry.categories || []
        var titleTop = 17
        var legendTop = paintTitle(context, width, titleTop)
        var legendBottom = paintLegend(
            context, series, width, legendTop + 7)
        var left = 50
        var right = 18
        var top = legendBottom + 8
        var bottom = 34
        var plotWidth = Math.max(40, width - left - right)
        var plotHeightValue = Math.max(60, height - top - bottom)
        var minimum = 0
        var maximum = 0
        var count = Math.max(1, categories.length)
        for (var s = 0; s < series.length; ++s) {
            var values = series[s].data || []
            count = Math.max(count, values.length)
            for (var v = 0; v < values.length; ++v) {
                var number = Number(values[v]) || 0
                minimum = Math.min(minimum, number)
                maximum = Math.max(maximum, number)
            }
        }
        if (maximum === minimum)
            maximum = minimum + 1

        function yFor(value) {
            return top + (maximum - Number(value))
                / (maximum - minimum) * plotHeightValue
        }

        context.font = "10px \"" + sansFamily + "\""
        context.textBaseline = "middle"
        context.textAlign = "right"
        for (var grid = 0; grid <= 4; ++grid) {
            var ratio = grid / 4
            var gridY = top + ratio * plotHeightValue
            var gridValue = maximum - ratio * (maximum - minimum)
            context.beginPath()
            context.moveTo(left, gridY)
            context.lineTo(left + plotWidth, gridY)
            context.setLineDash(grid === 4 ? [] : [4, 5])
            context.strokeStyle = canvasColor(borderColor)
            context.lineWidth = 1
            context.stroke()
            context.setLineDash([])
            context.fillStyle = canvasColor(mutedColor)
            context.fillText(
                formatNumber(gridValue), left - 7, gridY)
        }

        var groupWidth = plotWidth / count
        var labelStep = Math.max(
            1, Math.ceil((count * 48) / plotWidth))
        context.textAlign = "center"
        context.textBaseline = "top"
        for (var category = 0; category < count; ++category) {
            if (category % labelStep !== 0
                && category !== count - 1)
                continue
            var label = category < categories.length
                ? String(categories[category]) : String(category + 1)
            var center = left + groupWidth * (category + 0.5)
            context.fillStyle = canvasColor(mutedColor)
            context.fillText(label, center, top + plotHeightValue + 10)
        }

        for (var line = 0; line < series.length; ++line) {
            if (series[line].type !== "line")
                continue
            var lineValues = series[line].data || []
            context.beginPath()
            for (var point = 0; point < lineValues.length; ++point) {
                var pointX = left + groupWidth * (point + 0.5)
                var pointY = yFor(lineValues[point])
                if (point === 0)
                    context.moveTo(pointX, pointY)
                else
                    context.lineTo(pointX, pointY)
            }
            context.strokeStyle = seriesColor(line)
            context.lineWidth = 2.2
            context.lineJoin = "round"
            context.stroke()
            for (var marker = 0; marker < lineValues.length; ++marker) {
                context.beginPath()
                context.arc(
                    left + groupWidth * (marker + 0.5),
                    yFor(lineValues[marker]), 3.2, 0, Math.PI * 2)
                context.fillStyle = seriesColor(line)
                context.fill()
            }
        }

        var barSeries = []
        for (var b = 0; b < series.length; ++b) {
            if (series[b].type === "bar")
                barSeries.push({ index: b, series: series[b] })
        }
        if (barSeries.length > 0) {
            var groupInnerWidth = Math.min(
                groupWidth * 0.76,
                barSeries.length * 32 + Math.max(0, barSeries.length - 1) * 5)
            var barWidth = Math.max(
                3, (groupInnerWidth
                    - Math.max(0, barSeries.length - 1) * 5)
                    / barSeries.length)
            for (var barItem = 0;
                 barItem < barSeries.length; ++barItem) {
                var sourceIndex = barSeries[barItem].index
                var barValues = barSeries[barItem].series.data || []
                context.fillStyle = seriesColor(sourceIndex)
                for (var valueIndex = 0;
                     valueIndex < barValues.length; ++valueIndex) {
                    var zeroY = yFor(0)
                    var valueY = yFor(barValues[valueIndex])
                    var barX = left
                        + groupWidth * (valueIndex + 0.5)
                        - groupInnerWidth / 2
                        + barItem * (barWidth + 5)
                    context.fillRect(
                        barX, Math.min(zeroY, valueY),
                        barWidth, Math.max(1, Math.abs(zeroY - valueY)))
                }
            }
        }
    }

    function paintChart(context) {
        var width = chartCanvas.width
        var height = chartCanvas.height
        context.clearRect(0, 0, width, height)
        if (entry.chartType === "pie")
            paintPie(context, width, height)
        else
            paintCartesian(context, width, height)
        context.setLineDash([])
    }

    Rectangle {
        id: toolbar
        width: parent.width
        height: 32
        color: Qt.rgba(textColor.r, textColor.g, textColor.b, 0.055)

        Rectangle {
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            width: chartLabel.width + 14
            height: 19
            radius: 4
            color: Qt.rgba(accentColor.r, accentColor.g, accentColor.b, 0.11)

            Text {
                id: chartLabel
                anchors.centerIn: parent
                text: root.entry.languageLabel || "ECharts 原生"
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

    Canvas {
        id: chartCanvas
        y: toolbar.height
        width: parent.width
        height: root.plotHeight
        antialiasing: true
        renderStrategy: Canvas.Cooperative
        onPaint: root.paintChart(getContext("2d"))
    }
}
