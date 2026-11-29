import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtMultimedia 5.15

Item {
    id: root
    objectName: "VideoViewer"

    property url videoSource
    property string fileName: ""
    property bool active: true
    property bool darkTheme: true
    property color backgroundColor: darkTheme ? "#0b1016" : "#eef2f7"
    property color surfaceColor: darkTheme ? "#181d24" : "#ffffff"
    property color foregroundColor: darkTheme ? "#e8edf5" : "#1f2937"
    property color mutedColor: darkTheme ? "#9aa7b8" : "#64748b"
    property color accentColor: darkTheme ? "#84b4ff" : "#2563eb"
    property color borderColor: darkTheme ? "#344052" : "#d8dee8"
    property bool looping: false
    property bool fullscreen: false
    property bool muted: false
    property real volume: 0.8
    property real playbackRate: 1

    signal fullscreenRequested(bool fullscreen)

    readonly property bool playing:
        player.playbackState === MediaPlayer.PlayingState
    readonly property bool loading:
        player.status === MediaPlayer.Loading
        || player.status === MediaPlayer.Buffering
    readonly property bool mediaReady:
        player.status === MediaPlayer.LoadedMedia
        || player.status === MediaPlayer.Buffering
        || player.status === MediaPlayer.Buffered
        || player.status === MediaPlayer.Stalled
    readonly property string resolutionText: {
        const resolution = player.metaData
            ? player.metaData.resolution : null
        if (!resolution || !resolution.width || !resolution.height) {
            return ""
        }
        return resolution.width + " × " + resolution.height
    }

    function formatTime(milliseconds) {
        if (!milliseconds || milliseconds < 0) {
            return "00:00"
        }
        const totalSeconds = Math.floor(milliseconds / 1000)
        const hours = Math.floor(totalSeconds / 3600)
        const minutes = Math.floor((totalSeconds % 3600) / 60)
        const seconds = totalSeconds % 60
        const minuteText = hours > 0
            ? (minutes < 10 ? "0" : "") + minutes
            : minutes
        const secondText = (seconds < 10 ? "0" : "") + seconds
        return hours > 0
            ? hours + ":" + minuteText + ":" + secondText
            : minuteText + ":" + secondText
    }

    function togglePlayback() {
        if (player.status === MediaPlayer.NoMedia
            || player.status === MediaPlayer.InvalidMedia
            || player.status === MediaPlayer.Loading) {
            return
        }
        if (playing) {
            player.pause()
        } else {
            player.play()
        }
    }

    function seekBy(milliseconds) {
        const maximum = Math.max(0, player.duration)
        player.seek(Math.max(
            0, Math.min(maximum, player.position + milliseconds)))
    }

    function cyclePlaybackRate() {
        const rates = [0.5, 0.75, 1.0, 1.25, 1.5, 2.0]
        let index = 0
        let nearest = Math.abs(rates[0] - playbackRate)
        for (let candidate = 1; candidate < rates.length; ++candidate) {
            const distance = Math.abs(rates[candidate] - playbackRate)
            if (distance < nearest) {
                nearest = distance
                index = candidate
            }
        }
        playbackRate = rates[(index + 1) % rates.length]
    }

    function requestFullscreen(value) {
        const target = Boolean(value)
        if (fullscreen === target) {
            return
        }
        fullscreen = target
        fullscreenRequested(target)
    }

    function deactivate() {
        player.pause()
        active = false
        requestFullscreen(false)
    }

    onVideoSourceChanged: {
        player.stop()
        playProgress.value = 0
        active = true
    }
    onActiveChanged: {
        if (!active) {
            player.pause()
        }
    }

    Shortcut {
        sequence: "Space"
        enabled: root.active
        onActivated: root.togglePlayback()
    }
    Shortcut {
        sequence: "Left"
        enabled: root.active
        autoRepeat: true
        onActivated: root.seekBy(-5000)
    }
    Shortcut {
        sequence: "Right"
        enabled: root.active
        autoRepeat: true
        onActivated: root.seekBy(5000)
    }
    Shortcut {
        sequence: "M"
        enabled: root.active
        onActivated: root.muted = !root.muted
    }
    Shortcut {
        sequence: "F"
        enabled: root.active
        onActivated: root.requestFullscreen(!root.fullscreen)
    }
    Shortcut {
        sequence: "Escape"
        enabled: root.active && root.fullscreen
        onActivated: root.requestFullscreen(false)
    }

    component ViewerButton: Button {
        id: control

        property bool selected: false
        implicitHeight: 30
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
            color: control.selected
                ? Qt.rgba(root.accentColor.r,
                          root.accentColor.g,
                          root.accentColor.b, 0.24)
                : (control.down
                   ? Qt.rgba(root.accentColor.r,
                             root.accentColor.g,
                             root.accentColor.b, 0.28)
                   : (control.hovered
                      ? Qt.rgba(root.foregroundColor.r,
                                root.foregroundColor.g,
                                root.foregroundColor.b, 0.1)
                      : "transparent"))
            border.width: control.selected || control.visualFocus ? 1 : 0
            border.color: root.accentColor
        }
        ToolTip.visible: hovered
        ToolTip.delay: 500
        ToolTip.text: control.text
    }

    component ViewerSlider: Slider {
        id: control

        implicitHeight: 24
        padding: 0

        handle: Rectangle {
            x: control.leftPadding
               + (control.availableWidth - width) * control.visualPosition
            y: (control.availableHeight - height) / 2
            width: control.pressed ? 14 : 12
            height: width
            radius: width / 2
            color: control.enabled
                ? root.accentColor : root.mutedColor
        }
        background: Rectangle {
            x: control.leftPadding
            y: (control.availableHeight - implicitHeight) / 2
            width: control.availableWidth
            height: 4
            radius: 2
            color: Qt.rgba(root.foregroundColor.r,
                           root.foregroundColor.g,
                           root.foregroundColor.b, 0.18)

            Rectangle {
                width: control.visualPosition * parent.width
                height: parent.height
                radius: parent.radius
                color: root.accentColor
            }
        }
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
            spacing: 8

            Label {
                Layout.fillWidth: true
                text: root.fileName
                color: root.foregroundColor
                elide: Text.ElideMiddle
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }
            Label {
                visible: root.width >= 640
                text: root.resolutionText
                color: root.mutedColor
                font.pixelSize: 12
            }
            Label {
                text: root.playing ? qsTr("播放中") : qsTr("已暂停")
                color: root.playing ? root.accentColor : root.mutedColor
                font.pixelSize: 12
            }
        }
    }

    Rectangle {
        id: videoSurface
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: toolbar.bottom
        anchors.bottom: controls.top
        color: "#05080c"

        VideoOutput {
            id: videoOutput
            objectName: "videoOutput"
            anchors.fill: parent
            source: player
            fillMode: VideoOutput.PreserveAspectFit
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            cursorShape: Qt.PointingHandCursor
            onDoubleClicked: root.requestFullscreen(!root.fullscreen)
            onClicked: root.togglePlayback()
        }

        Rectangle {
            anchors.centerIn: parent
            width: 72
            height: 72
            radius: 36
            visible: !root.playing && !root.loading
            color: Qt.rgba(0, 0, 0, 0.58)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.28)

            Text {
                anchors.centerIn: parent
                text: "▶"
                color: "#ffffff"
                font.pixelSize: 28
            }
        }

        BusyIndicator {
            anchors.centerIn: parent
            running: root.loading
            visible: running
        }

        Column {
            anchors.centerIn: parent
            spacing: 8
            visible: player.error !== MediaPlayer.NoError

            Label {
                text: qsTr("无法播放这个视频")
                color: "#ffffff"
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Label {
                width: Math.min(520, videoSurface.width - 48)
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: qsTr("播放器错误 %1，状态 %2")
                          .arg(player.error)
                          .arg(player.status)
                      + (player.errorString.length > 0
                         ? "\n" + player.errorString : "")
                      + qsTr("\n文件可能不受当前系统编解码器支持。")
                color: "#cbd5e1"
                font.pixelSize: 12
            }
        }
    }

    Rectangle {
        id: controls
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 88
        color: root.surfaceColor
        border.width: 1
        border.color: root.borderColor

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            anchors.topMargin: 6
            anchors.bottomMargin: 6
            spacing: 3

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                Label {
                    text: root.formatTime(player.position)
                    color: root.mutedColor
                    font.pixelSize: 11
                    font.family: "Consolas"
                }
                ViewerSlider {
                    id: playProgress
                    Layout.fillWidth: true
                    from: 0
                    to: Math.max(1, player.duration)
                    value: 0
                    enabled: player.seekable && player.duration > 0
                    onMoved: player.seek(value)
                }
                Label {
                    text: root.formatTime(player.duration)
                    color: root.mutedColor
                    font.pixelSize: 11
                    font.family: "Consolas"
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 5

                ViewerButton {
                    implicitWidth: 40
                    text: root.playing ? "❚❚" : "▶"
                    ToolTip.text: root.playing ? qsTr("暂停") : qsTr("播放")
                    onClicked: root.togglePlayback()
                }
                ViewerButton {
                    text: "↺"
                    ToolTip.text: qsTr("回到开头")
                    onClicked: {
                        player.seek(0)
                        player.pause()
                    }
                }
                ViewerButton {
                    text: root.muted ? "🔇" : "🔊"
                    ToolTip.text: root.muted ? qsTr("取消静音") : qsTr("静音")
                    onClicked: root.muted = !root.muted
                }
                ViewerSlider {
                    Layout.preferredWidth: root.width >= 700 ? 120 : 72
                    from: 0
                    to: 1
                    value: root.volume
                    enabled: !root.muted
                    onMoved: root.volume = value
                }

                Item { Layout.fillWidth: true }

                ViewerButton {
                    text: {
                        const value = root.playbackRate
                        return (value === Math.round(value)
                            ? value.toFixed(0)
                            : value.toFixed(2).replace(/0$/, ""))
                            + "×"
                    }
                    ToolTip.text: qsTr("切换播放速度")
                    onClicked: root.cyclePlaybackRate()
                }
                ViewerButton {
                    text: "↻"
                    selected: root.looping
                    ToolTip.text: root.looping ? qsTr("关闭循环") : qsTr("循环播放")
                    onClicked: root.looping = !root.looping
                }
                ViewerButton {
                    text: "⛶"
                    selected: root.fullscreen
                    ToolTip.text: root.fullscreen ? qsTr("退出全屏") : qsTr("全屏")
                    onClicked: root.requestFullscreen(!root.fullscreen)
                }
            }
        }
    }

    MediaPlayer {
        id: player
        objectName: "videoPlayer"
        source: root.videoSource
        autoPlay: false
        muted: root.muted
        volume: root.volume
        playbackRate: root.playbackRate

        onPositionChanged: {
            if (!playProgress.pressed) {
                playProgress.value = position
            }
        }
        onDurationChanged: playProgress.value = position
        onStatusChanged: {
            if (status === MediaPlayer.EndOfMedia && root.looping) {
                seek(0)
                play()
            }
        }
    }
}
