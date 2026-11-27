#include "Md4cMarkdownRendererPlugin.h"

#include "nebula/markdown/MarkdownRenderer.h"

Md4cMarkdownRendererPlugin::Md4cMarkdownRendererPlugin(QObject* parent)
    : QObject(parent)
{
}

Nebula::Plugin::MarkdownRendererDescriptor
Md4cMarkdownRendererPlugin::descriptor() const
{
    Nebula::Plugin::MarkdownRendererDescriptor descriptor;
    descriptor.id = QStringLiteral("md4c-html");
    descriptor.name = QStringLiteral("md4c 安全 HTML");
    descriptor.description = QStringLiteral(
        "使用 md4c 生成安全 GFM HTML，显示层保持独立。");
    return descriptor;
}

QString Md4cMarkdownRendererPlugin::renderHtml(
    const QString& markdown) const
{
    // Explicitly call the built-in implementation. If MarkdownCore is ever
    // linked as a shared library, this prevents the host's plugin hook from
    // recursively invoking the same plugin.
    return QStringLiteral("<!--nebula-markdown-plugin:md4c-->\n")
        + MarkdownRenderer::toHtmlBuiltin(markdown);
}
