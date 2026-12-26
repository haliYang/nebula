#pragma once

#include <QtGlobal>
#include <QString>

namespace ContentZoom {

inline constexpr qreal kDefaultFactor = 1.1;
inline constexpr int kWheelStep = 120;
inline constexpr int kPercentStep = 10;
inline constexpr int kMinimumPercent = 50;
inline constexpr int kMaximumPercent = 300;

inline QString fixedWebScrollbarScript(qreal zoomFactor)
{
    const qreal zoom = qBound<qreal>(0.25, zoomFactor, 5.0);
    return QStringLiteral(
        "(function(){"
        "var root=document.documentElement;"
        "if(!root){return false;}"
        "var systemScale=(window.devicePixelRatio||1)/%1;"
        "function pixels(value){"
        "var scale=window.visualViewport"
        "?window.visualViewport.scale:1;"
        "var deviceScale=(window.devicePixelRatio||1)"
        "*Math.max(0.25,scale||1);"
        "return (value*systemScale/deviceScale).toFixed(4)+'px';"
        "}"
        "function apply(){"
        "root.style.setProperty("
        "'--nebula-scrollbar-width',pixels(10));"
        "root.style.setProperty("
        "'--nebula-scrollbar-height',pixels(10));"
        "root.style.setProperty("
        "'--nebula-scrollbar-border',pixels(2));"
        "root.style.setProperty("
        "'--nebula-scrollbar-radius',pixels(8));"
        "root.style.setProperty("
        "'--nebula-scrollbar-min-length',pixels(28));"
        "}"
        "window.nebulaSyncFixedScrollbars=apply;"
        "if(!window.nebulaFixedScrollbarListeners){"
        "window.nebulaFixedScrollbarListeners=true;"
        "window.addEventListener('resize',apply);"
        "window.addEventListener('load',apply);"
        "if(window.visualViewport){"
        "window.visualViewport.addEventListener('resize',apply);"
        "}"
        "}"
        "apply();"
        "return true;"
        "})();")
        .arg(QString::number(zoom, 'f', 4));
}

} // namespace ContentZoom
