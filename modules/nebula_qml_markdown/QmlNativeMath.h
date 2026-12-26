#pragma once

#include <QString>
#include <QVariantMap>

/**
 * @brief 将常用 TeX 公式排版为不依赖 WebEngine 的 SVG。
 *
 * 返回值包含浅色/深色主题 SVG、逻辑宽高和结构化状态。无法识别的内容仍由
 * QML 公式块使用 Unicode 文本回退，不直接丢弃源码。
 */
namespace QmlNativeMath {
QVariantMap render(const QString& source);
}
