#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QString>

/**
 * @brief 将 md4c 安全 HTML 转换为 QML RichText 可用的主题化片段。
 *
 * 块级结构由 QmlMarkdownBlocks 负责；本类统一处理强调、链接、行内代码、
 * 任务标记和公式降级，避免各 QML 页面重复拼接样式。
 */
namespace QmlMarkdownFormatter {

QString inlineHtml(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options =
        MarkdownRenderer::RenderOptions());
QString highlightedCode(const QString& code, const QString& language);
QString mathText(const QString& formula);

} // namespace QmlMarkdownFormatter
