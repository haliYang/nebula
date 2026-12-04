#include "PreviewWebTheme.h"

#include "PreviewCoordinator.h"

#include <QColor>

namespace {
QString cssColor(QColor color)
{
    if (color.alpha() >= 255) {
        return color.name();
    }
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

} // namespace

QString PreviewWebTheme::css(const PreviewStyle& style)
{
    QString backgroundRule = QStringLiteral(
        "body{background-color:%1!important;"
        "background-image:none!important;}")
        .arg(cssColor(style.backgroundBase));
    if (!style.backgroundImagePath.isEmpty()) {
        // Markdown Web documents already contain a fixed background image and
        // one theme-tinted overlay. Keep the page itself transparent so the
        // image is not dimmed by a second background stack.
        backgroundRule = QStringLiteral(
            "html,body{background-color:transparent!important;"
            "background-image:none!important;}");
    }
    return QStringLiteral(
        ":root{"
        "--md-background:%1!important;"
        "--md-surface:%2!important;"
        "--md-text:%3!important;"
        "--md-muted:%4!important;"
        "--md-accent:%5!important;"
        "--md-border:%6!important;"
        "--md-code-background:%7!important;"
        "--md-dark-mode:%8!important;"
        "--md-sans:'%9';--md-mono:'%10';"
        "color-scheme:%11;}"
        "%12"
        "html,body{color:%3!important;}"
        "body{font-family:'%9'!important;font-size:%13!important;}"
        "h1,h2,h3,h4,h5,h6,a{color:%5!important;}"
        "h1{border-bottom-color:%6!important;}"
        "blockquote,.markdown-alert,.admonition-note,"
        ".admonition-tip,.admonition-important,.admonition-warning,"
        ".admonition-caution,.mermaid-diagram{"
        "background:%2!important;border-color:%6!important;}"
        "code,pre,.code-shell{background:%7!important;"
        "color:%14!important;border-color:%6!important;}"
        ".code-toolbar{color:%4!important;border-color:%6!important;}"
        ".code-toolbar button,.mermaid-toolbar button{"
        "background:%1!important;color:%4!important;"
        "border-color:%6!important;}"
        ".code-toolbar button:hover,.mermaid-toolbar button:hover{"
        "color:%3!important;border-color:%5!important;}"
        "::-webkit-scrollbar-thumb{background:%6!important;}"
        "::-webkit-scrollbar-thumb:hover{background:%5!important;}"
        "th{background:%7!important;color:%3!important;}"
        "th,td{border-color:%6!important;}")
        .arg(
            cssColor(style.backgroundBase),
            cssColor(style.surface),
            cssColor(style.text),
            cssColor(style.muted),
            cssColor(style.accent),
            cssColor(style.border),
            cssColor(style.codeSurface),
            style.darkTheme ? QStringLiteral("1") : QStringLiteral("0"),
            style.sansFamily,
            style.monoFamily,
            style.darkTheme ? QStringLiteral("dark") : QStringLiteral("light"),
            backgroundRule,
            style.bodySize,
            cssColor(style.codeText));
}
