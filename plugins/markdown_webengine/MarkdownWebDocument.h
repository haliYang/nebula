#pragma once

#include <QString>

/**
 * @brief WebEngine Markdown 排版参数。
 *
 * Widget 与 QML 两个前端使用同一个生成器，避免代码块、表格和强调样式
 * 在不同界面中发生漂移。
 */
struct MarkdownWebStyle {
    QString background;
    QString text;
    QString title;
    QString accent;
    QString codeBackground;
    QString codeText;
    QString mutedText;
    QString border;
    QString success;
    QString error;
    QString family;
    QString monospace;
    QString bodySize;
    QString smallSize;
    QString codeSize;
    QString titleSize;
    QString smallRadius;
    QString cardRadius;
    QString surface;
    QString userSurface;
    QString userBorder;
    QString errorSurface;
};

namespace MarkdownWebDocument {

/**
 * @brief 生成包含 highlight.js、KaTeX 和主题 CSS 的完整 HTML。
 * bodyHtml 必须来自 MarkdownRenderer::toHtml()，调用方不得传入原始 HTML。
 */
QString build(const QString& bodyHtml, const MarkdownWebStyle& style,
              bool scrollable = false);

/// 生成流式更新所需的增强函数；完整文档也会包含同一脚本。
QString enhancementScript();

} // namespace MarkdownWebDocument

