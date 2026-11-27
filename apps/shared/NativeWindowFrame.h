#pragma once

#include <QColor>
#include <QtGlobal>

#ifdef Q_OS_WIN
#include <dwmapi.h>
#include <windows.h>

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWA_BORDER_COLOR
#define DWMWA_BORDER_COLOR 34
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif
#endif

namespace nebula::ui {

/**
 * @brief 为无边框窗口启用系统圆角、边框和投影。
 *
 * Windows 11 的 DWM 会在窗口外侧生成柔和阴影，并在缩放、最大化和
 * 跨显示器移动时自动维护圆角。不支持的旧系统会安全忽略对应属性。
 */
inline void applyNativeWindowFrame(quintptr windowId, const QColor& borderColor)
{
#ifdef Q_OS_WIN
    HWND window = reinterpret_cast<HWND>(windowId);
    if (!window) {
        return;
    }

    const int cornerPreference = DWMWCP_ROUND;
    DwmSetWindowAttribute(
        window, DWMWA_WINDOW_CORNER_PREFERENCE,
        &cornerPreference, sizeof(cornerPreference));

    const DWMNCRENDERINGPOLICY renderingPolicy = DWMNCRP_ENABLED;
    DwmSetWindowAttribute(
        window, DWMWA_NCRENDERING_POLICY,
        &renderingPolicy, sizeof(renderingPolicy));

    const COLORREF color = RGB(
        borderColor.red(), borderColor.green(), borderColor.blue());
    DwmSetWindowAttribute(
        window, DWMWA_BORDER_COLOR, &color, sizeof(color));

    // 1px 的非客户区扩展让 DWM 把无边框窗口视作普通可投影窗口。
    const MARGINS margins = {1, 1, 1, 1};
    DwmExtendFrameIntoClientArea(window, &margins);
#else
    Q_UNUSED(windowId)
    Q_UNUSED(borderColor)
#endif
}

} // namespace nebula::ui
