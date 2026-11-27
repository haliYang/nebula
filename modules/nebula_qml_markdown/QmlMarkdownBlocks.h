#pragma once

#include <QVariantList>

/**
 * @brief 将 Markdown 拆成适合 QML Repeater 渲染的块。
 *
 * 段落和强调仍使用 Qt 富文本；代码、表格和引用使用独立 QML 组件，
 * 避免 Qt Quick RichText 对 GFM 表格和代码块支持不足。
 */
namespace QmlMarkdownBlocks {
QVariantList parse(const QString& markdown);
}

