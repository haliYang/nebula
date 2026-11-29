import QtQuick 2.15

/**
 * 共享 Markdown 内容视图。
 *
 * 独立 QML 前端和 Widget 混合界面只提供主题令牌与交互回调，块排版、
 * 列表、代码、表格和提示样式全部由该组件及子组件复用。
 */
Item {
    id: root

    property var blocks: []
    property var themeColors: ({})
    property string sansFamily: "Microsoft YaHei UI"
    property string monoFamily: "Consolas"
    property int bodyPixelSize: 14
    property int codePixelSize: 13
    property int cardRadius: 8
    property bool linkEnabled: true

    readonly property color textColor:
        themeColors && themeColors.appText !== undefined
            ? themeColors.appText : "#E8EDF5"
    readonly property color mutedColor:
        themeColors && themeColors.appTextMuted !== undefined
            ? themeColors.appTextMuted : "#929CAD"
    readonly property color accentColor:
        themeColors && themeColors.appAccent !== undefined
            ? themeColors.appAccent : "#84B4FF"
    readonly property color successColor:
        themeColors && themeColors.appSuccess !== undefined
            ? themeColors.appSuccess : "#76D7B3"
    readonly property color errorColor:
        themeColors && themeColors.appError !== undefined
            ? themeColors.appError : "#FFAAA8"
    readonly property color borderColor:
        themeColors && themeColors.appBorder !== undefined
            ? themeColors.appBorder : "#3B4452"
    readonly property color codeSurfaceColor:
        themeColors && themeColors.appCodeSurface !== undefined
            ? themeColors.appCodeSurface : "#0B0F14"
    readonly property color codeTextColor:
        themeColors && themeColors.appCodeText !== undefined
            ? themeColors.appCodeText : "#D8E1EF"
    readonly property color selectionColor:
        themeColors && themeColors.appSelection !== undefined
            ? themeColors.appSelection : "#4069A6"

    signal linkActivated(string link)
    signal copyRequested(string text)
    signal taskToggleRequested(int taskIndex)

    implicitHeight: blockColumn.implicitHeight
    height: implicitHeight

    Column {
        id: blockColumn
        width: root.width
        spacing: 8

        Repeater {
            model: root.blocks

            delegate: MarkdownBlock {
                width: blockColumn.width
                entry: modelData
                themeColors: root.themeColors
                sansFamily: root.sansFamily
                monoFamily: root.monoFamily
                bodyPixelSize: root.bodyPixelSize
                codePixelSize: root.codePixelSize
                cardRadius: root.cardRadius
                textColor: root.textColor
                mutedColor: root.mutedColor
                accentColor: root.accentColor
                successColor: root.successColor
                errorColor: root.errorColor
                borderColor: root.borderColor
                codeSurfaceColor: root.codeSurfaceColor
                codeTextColor: root.codeTextColor
                selectionColor: root.selectionColor
                linkEnabled: root.linkEnabled

                onLinkActivated: function(link) {
                    root.linkActivated(link)
                }
                onCopyRequested: function(text) {
                    root.copyRequested(text)
                }
                onTaskToggleRequested: function(taskIndex) {
                    root.taskToggleRequested(taskIndex)
                }
            }
        }
    }
}
