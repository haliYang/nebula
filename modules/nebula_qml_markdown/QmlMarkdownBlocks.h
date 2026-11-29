#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QVariantList>

/**
 * @brief 将 Markdown 拆成适合 QML Repeater 渲染的块。
 *
 * 解析结果是与具体 Message/Controller 解耦的 QVariantList：列表项、表格
 * 单元格、代码语言和提示块都由 QML 视图按语义消费。RichText 只负责块内
 * 行内样式，不再承担列表、代码和表格的整块排版。
 */
namespace QmlMarkdownBlocks {
QVariantList parse(const QString& markdown);
QVariantList parse(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options);
}

