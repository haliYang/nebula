#pragma once

#include <QString>
#include <QVariantMap>

/**
 * @brief 解析 ECharts JSON 中常用的饼图、柱状图和折线图配置。
 *
 * 返回的数据已转换为 QML Canvas 可直接绘制的结构；不支持的图表类型
 * 返回空映射并回退为代码块。
 */
namespace QmlNativeCharts {
QVariantMap parse(const QString& language, const QString& source);
}
