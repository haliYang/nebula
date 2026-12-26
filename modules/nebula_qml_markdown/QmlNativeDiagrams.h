#pragma once

#include <QString>
#include <QVariantMap>

/**
 * @brief 将常用图表源码布局成 QML 原生绘图块。
 *
 * 支持 Mermaid/flowchart 流程图以及 Markdown/Mermaid 思维导图。
 * 返回空映射表示当前源码不在原生支持的子集内，调用方应回退为代码块。
 */
namespace QmlNativeDiagrams {
QVariantMap parse(const QString& language, const QString& source);
}
