#include "nebula/markdown/MarkdownRenderer.h"

#include "md4c-html.h"

#include <QByteArray>
#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextDocument>
#include <QVector>

#include <atomic>
#include <mutex>

namespace {
std::atomic<MarkdownRenderer::Backend> g_activeBackend{
    MarkdownRenderer::Backend::Md4c};
std::mutex g_htmlHookMutex;
MarkdownRenderer::HtmlHook g_htmlHook;
const void* g_htmlHookOwner = nullptr;
thread_local bool g_htmlHookActive = false;

/**
 * md4c 的输出回调可能以一个 UTF-8 字符为单位，也可能一次给出整块 HTML。
 * 先累计原始字节，待完整渲染结束后再统一转成 QString，避免截断多字节字符。
 */
void appendHtmlChunk(const MD_CHAR* text, MD_SIZE size, void* userData)
{
    auto* output = static_cast<QByteArray*>(userData);
    output->append(text, static_cast<int>(size));
}

QString escapedParagraph(const QString& text)
{
    QString escaped = text.toHtmlEscaped();
    escaped.replace(QLatin1Char('\n'), QStringLiteral("<br>"));
    return QStringLiteral("<p>%1</p>").arg(escaped);
}

QString decodeHtmlAttribute(QString value)
{
    value.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    value.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
    value.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    return value;
}

QString normalizedHexColor(QString value)
{
    value = value.trimmed().toLower();
    static const QRegularExpression hexColor(
        QStringLiteral("^#([0-9a-f]{3}|[0-9a-f]{6})$"));
    const QRegularExpressionMatch match = hexColor.match(value);
    if (!match.hasMatch()) {
        return QString();
    }
    QString digits = match.captured(1);
    if (digits.size() == 3) {
        digits = QStringLiteral("%1%1%2%2%3%3")
                     .arg(digits.at(0))
                     .arg(digits.at(1))
                     .arg(digits.at(2));
    }
    return QLatin1Char('#') + digits;
}

QString sanitizeHighlightTags(const QString& html)
{
    static const QRegularExpression openingTag(
        QStringLiteral("<mark\\b([^>]*)>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression styleAttribute(
        QStringLiteral("(?:^|\\s)style\\s*=\\s*([\"'])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption
            | QRegularExpression::DotMatchesEverythingOption);

    QString result;
    int cursor = 0;
    auto matches = openingTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += html.mid(cursor, match.capturedStart() - cursor);

        QString backgroundColor;
        QString foregroundColor;
        const QRegularExpressionMatch style =
            styleAttribute.match(match.captured(1));
        if (style.hasMatch()) {
            const QStringList declarations =
                style.captured(2).split(QLatin1Char(';'));
            for (const QString& declaration : declarations) {
                const int colon = declaration.indexOf(QLatin1Char(':'));
                if (colon <= 0) {
                    continue;
                }
                const QString property =
                    declaration.left(colon).trimmed().toLower();
                const QString color =
                    normalizedHexColor(declaration.mid(colon + 1));
                if (color.isEmpty()) {
                    continue;
                }
                if (property == QStringLiteral("background-color")) {
                    backgroundColor = color;
                } else if (property == QStringLiteral("color")) {
                    foregroundColor = color;
                }
            }
        }

        result += QStringLiteral("<mark");
        if (!backgroundColor.isEmpty()) {
            result += QStringLiteral(
                " style=\"background-color:%1;").arg(backgroundColor);
            if (!foregroundColor.isEmpty()) {
                result += QStringLiteral("color:%1;").arg(foregroundColor);
            }
            result += QLatin1Char('"');
        }
        result += QLatin1Char('>');
        cursor = match.capturedEnd();
    }
    result += html.mid(cursor);
    return result;
}

QString sanitizeRawHtml(QString html)
{
    static const QRegularExpression executableBlocks(
        QStringLiteral(
            "<(script|iframe|object|embed|form|base|meta)\\b"
            "[^>]*>[\\s\\S]*?</\\1\\s*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression emptyExecutableBlocks(
        QStringLiteral(
            "<(script|iframe|object|embed|form|base|meta)\\b"
            "[^>]*?/?>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression eventAttributes(
        QStringLiteral(
            "\\s(on[a-z0-9_-]+)\\s*=\\s*"
            "(?:\"[^\"]*\"|'[^']*'|[^\\s>]+)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression javascriptUrls(
        QStringLiteral(
            "\\s(href|src|action|formaction)\\s*=\\s*"
            "(?:\"\\s*javascript:[^\"]*\"|'\\s*javascript:[^']*'|"
            "javascript:[^\\s>]+)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression srcdocAttributes(
        QStringLiteral(
            "\\s(srcdoc)\\s*=\\s*"
            "(?:\"[^\"]*\"|'[^']*'|[^\\s>]+)"),
        QRegularExpression::CaseInsensitiveOption);

    html.replace(executableBlocks, QString());
    html.replace(emptyExecutableBlocks, QString());
    html.replace(eventAttributes, QString());
    html.replace(javascriptUrls, QString());
    html.replace(srcdocAttributes, QString());
    return sanitizeHighlightTags(html);
}

QUrl resolveLocalImage(const QString& source, const QUrl& baseUrl)
{
    QString value = decodeHtmlAttribute(source.trimmed());
    if (value.startsWith(QLatin1Char('<')) && value.endsWith(QLatin1Char('>'))) {
        value = value.mid(1, value.size() - 2).trimmed();
    }
    if (value.isEmpty()) {
        return QUrl();
    }

    const QUrl input = QDir::isAbsolutePath(value)
        ? QUrl::fromLocalFile(value) : QUrl(value);
    const QUrl resolved = input.isRelative()
        ? baseUrl.resolved(input) : input;
    if (!resolved.isLocalFile()) {
        return QUrl();
    }

    const QFileInfo file(resolved.toLocalFile());
    static const QSet<QString> imageExtensions = {
        QStringLiteral("bmp"),
        QStringLiteral("gif"),
        QStringLiteral("ico"),
        QStringLiteral("jpeg"),
        QStringLiteral("jpg"),
        QStringLiteral("png"),
        QStringLiteral("svg"),
        QStringLiteral("webp")
    };
    if (!file.isFile()
        || !imageExtensions.contains(file.suffix().toLower())) {
        return QUrl();
    }
    return QUrl::fromLocalFile(file.canonicalFilePath());
}

bool imagePolicyAllowsLocal(
    MarkdownRenderer::ImagePolicy policy)
{
    return policy == MarkdownRenderer::ImagePolicy::AllowLocalFiles
        || policy
            == MarkdownRenderer::ImagePolicy::AllowLocalFilesAndData;
}

QString safeEmbeddedImageSource(const QString& source)
{
    QString value = decodeHtmlAttribute(source.trimmed());
    if (value.startsWith(QLatin1Char('<'))
        && value.endsWith(QLatin1Char('>'))) {
        value = value.mid(1, value.size() - 2).trimmed();
    }
    static const QRegularExpression embeddedImage(
        QStringLiteral(
            "^data:image/(png|jpeg|jpg|gif|webp|bmp|x-icon|svg\\+xml)"
            ";base64,[A-Za-z0-9+/=]+$"),
        QRegularExpression::CaseInsensitiveOption);
    if (value.isEmpty()
        || value.size() > 48 * 1024 * 1024
        || !embeddedImage.match(value).hasMatch()) {
        return QString();
    }
    return value;
}

QString sanitizeImages(
    const QString& html,
    const MarkdownRenderer::RenderOptions& options)
{
    if (options.imagePolicy == MarkdownRenderer::ImagePolicy::Strip) {
        QString stripped = html;
        stripped.remove(QRegularExpression(
            QStringLiteral("<img\\b[^>]*>"),
            QRegularExpression::CaseInsensitiveOption));
        return stripped;
    }

    static const QRegularExpression imageTag(
        QStringLiteral("<img\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression sourceAttribute(
        QStringLiteral("\\bsrc\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression altAttribute(
        QStringLiteral("\\balt\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression titleAttribute(
        QStringLiteral("\\btitle\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);

    QString sanitized;
    int cursor = 0;
    auto matches = imageTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        sanitized += html.mid(cursor, match.capturedStart() - cursor);
        cursor = match.capturedEnd();

        const QRegularExpressionMatch sourceMatch =
            sourceAttribute.match(match.captured());
        if (!sourceMatch.hasMatch()) {
            continue;
        }
        const QString sourceText =
            decodeHtmlAttribute(sourceMatch.captured(2));
        QString safeSource;
        if (options.imagePolicy
            == MarkdownRenderer::ImagePolicy::AllowLocalFilesAndData) {
            safeSource = safeEmbeddedImageSource(sourceText);
        }
        QUrl image;
        if (safeSource.isEmpty()
            && imagePolicyAllowsLocal(options.imagePolicy)) {
            image = resolveLocalImage(
                sourceText, options.baseUrl);
        }
        if (safeSource.isEmpty() && !image.isValid()) {
            continue;
        }
        if (safeSource.isEmpty()) {
            safeSource =
                image.toString(QUrl::FullyEncoded);
        }

        const QRegularExpressionMatch altMatch =
            altAttribute.match(match.captured());
        const QString alt = altMatch.hasMatch()
            ? decodeHtmlAttribute(altMatch.captured(2))
            : QString();
        QString tag = QStringLiteral("<img src=\"%1\" alt=\"%2\"")
            .arg(safeSource, alt.toHtmlEscaped());
        const QRegularExpressionMatch titleMatch =
            titleAttribute.match(match.captured());
        if (titleMatch.hasMatch()) {
            tag += QStringLiteral(" title=\"%1\"")
                .arg(decodeHtmlAttribute(
                    titleMatch.captured(2)).toHtmlEscaped());
        }
        sanitized += tag + QLatin1Char('>');
    }
    sanitized += html.mid(cursor);
    return sanitized;
}

QString sanitizeQtMarkdown(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options)
{
    QString safe = markdown;
    safe.remove(QRegularExpression(
        QStringLiteral("<img\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption));

    const QRegularExpression image(
        QStringLiteral("!\\[([^\\]]*)\\]\\(([^\\)]*)\\)"));
    QString result;
    int cursor = 0;
    auto matches = image.globalMatch(safe);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += safe.mid(cursor, match.capturedStart() - cursor);
        cursor = match.capturedEnd();

        const QString alt = match.captured(1);
        QString source = match.captured(2).trimmed();
        source.remove(QRegularExpression(
            QStringLiteral("\\s+[\"'].*[\"']\\s*$")));
        QString safeSource;
        QUrl imageUrl;
        if (options.imagePolicy
            == MarkdownRenderer::ImagePolicy::AllowLocalFilesAndData) {
            safeSource = safeEmbeddedImageSource(source);
        }
        if (safeSource.isEmpty()
            && imagePolicyAllowsLocal(options.imagePolicy)) {
            imageUrl = resolveLocalImage(source, options.baseUrl);
        }
        if (!safeSource.isEmpty() || imageUrl.isValid()) {
            if (safeSource.isEmpty()) {
                safeSource =
                    imageUrl.toString(QUrl::FullyEncoded);
            }
            result += QStringLiteral("![%1](<%2>)")
                .arg(alt, safeSource);
        } else {
            result += alt;
        }
    }
    result += safe.mid(cursor);
    return result;
}
}

void MarkdownRenderer::setHtmlHook(const void* owner, HtmlHook hook)
{
    std::lock_guard<std::mutex> lock(g_htmlHookMutex);
    g_htmlHookOwner = owner;
    g_htmlHook = std::move(hook);
}

void MarkdownRenderer::clearHtmlHook(const void* owner)
{
    std::lock_guard<std::mutex> lock(g_htmlHookMutex);
    if (g_htmlHookOwner != owner) {
        return;
    }
    g_htmlHook = HtmlHook();
    g_htmlHookOwner = nullptr;
}

void MarkdownRenderer::setActiveBackend(Backend backend)
{
    g_activeBackend.store(backend, std::memory_order_release);
}

MarkdownRenderer::Backend MarkdownRenderer::activeBackend()
{
    return g_activeBackend.load(std::memory_order_acquire);
}

QString MarkdownRenderer::backendId(Backend backend)
{
    switch (backend) {
    case Backend::QtMarkdown:
        return QStringLiteral("qt");
    case Backend::WebEngine:
        return QStringLiteral("webengine");
    case Backend::QmlNative:
        return QStringLiteral("qml");
    case Backend::Md4c:
    default:
        return QStringLiteral("md4c");
    }
}

MarkdownRenderer::Backend MarkdownRenderer::backendFromId(const QString& id)
{
    if (id == QStringLiteral("qt")) {
        return Backend::QtMarkdown;
    }
    if (id == QStringLiteral("webengine")) {
        return Backend::WebEngine;
    }
    if (id == QStringLiteral("qml")) {
        return Backend::QmlNative;
    }
    return Backend::Md4c;
}

QString MarkdownRenderer::toHtml(const QString& markdown)
{
    if (markdown.isEmpty()) {
        return QString();
    }

    // Copy the callback while holding the lock, then release it before invoking
    // third-party code. The thread-local guard prevents an incorrectly linked
    // shared module from recursively calling its own hook.
    HtmlHook hook;
    if (!g_htmlHookActive) {
        std::lock_guard<std::mutex> lock(g_htmlHookMutex);
        hook = g_htmlHook;
    }
    if (hook) {
        g_htmlHookActive = true;
        struct HookGuard {
            ~HookGuard() { g_htmlHookActive = false; }
        } guard;
        return hook(markdown);
    }

    return toHtmlBuiltin(markdown);
}

QString MarkdownRenderer::toHtml(
    const QString& markdown, const RenderOptions& options)
{
    // 动态渲染钩子不接收 RenderOptions；需要保留源码换行时直接走内置 md4c。
    if (options.imagePolicy == ImagePolicy::Strip
        && !options.preserveLineBreaks) {
        return toHtml(markdown);
    }
    return toHtmlBuiltin(markdown, options);
}

QString MarkdownRenderer::toHtmlBuiltin(const QString& markdown)
{
    return toHtmlBuiltin(markdown, RenderOptions());
}

QString MarkdownRenderer::toHtmlBuiltin(
    const QString& markdown, const RenderOptions& options)
{
    if (markdown.isEmpty()) {
        return QString();
    }
    const QByteArray input = markdown.toUtf8();
    QByteArray htmlBytes;
    htmlBytes.reserve(input.size() + input.size() / 2);

    // 允许文档中的安全 HTML，并启用 ==highlight==；危险标签在渲染后清理。
    // 编辑器预览需要保留源码中的单行换行；默认仍遵循 CommonMark 软换行语义。
    unsigned int parserFlags =
        MD_DIALECT_GITHUB | MD_FLAG_LATEXMATHSPANS
        | MD_FLAG_HIGHLIGHT;
    if (options.preserveLineBreaks) {
        parserFlags |= MD_FLAG_HARD_SOFT_BREAKS;
    }
    const int result = md_html(
        input.constData(),
        static_cast<MD_SIZE>(input.size()),
        &appendHtmlChunk,
        &htmlBytes,
        parserFlags,
        0);
    if (result != 0) {
        return escapedParagraph(markdown);
    }

    QString html = QString::fromUtf8(htmlBytes);
    html = sanitizeRawHtml(html);
    html = sanitizeImages(html, options);

    // 保留可识别的任务语义，显示层可以在不依赖原生 input 的情况下增强交互。
    html.replace(
        QRegularExpression(QStringLiteral("<input\\b[^>]*checked[^>]*>"),
                           QRegularExpression::CaseInsensitiveOption),
        QStringLiteral(
            "<span class=\"task-checkbox is-checked\" "
            "data-task-checked=\"true\">☑</span> "));
    html.replace(
        QRegularExpression(QStringLiteral("<input\\b[^>]*>"),
                           QRegularExpression::CaseInsensitiveOption),
        QStringLiteral(
            "<span class=\"task-checkbox\" "
            "data-task-checked=\"false\">☐</span> "));

    // md4c 会把松散列表项中的任务复选框放在首个 <p> 前面，
    // 块级段落会把复选框和文字拆到两行；将复选框移入首个段落。
    html.replace(
        QRegularExpression(
            QStringLiteral(
                "(<li\\b[^>]*class=\"task-list-item\"[^>]*>)\\s*"
                "(<span\\b[^>]*class=\"task-checkbox\\b[^>]*>[^<]*</span>)\\s*"
                "(<p\\b[^>]*>)"),
            QRegularExpression::CaseInsensitiveOption),
        QStringLiteral("\\1\\3\\2 "));

    // QTextDocument 能解析 <del>，但部分 Qt 5 样式后端不会绘制删除线。
    // 显式转换为受支持的 text-decoration，保证 GFM 删除线可见。
    html.replace(QStringLiteral("<del>"),
                 QStringLiteral("<span style=\"text-decoration: line-through;\">"),
                 Qt::CaseInsensitive);
    html.replace(QStringLiteral("</del>"),
                 QStringLiteral("</span>"),
                 Qt::CaseInsensitive);
    return html;
}

void MarkdownRenderer::renderQtMarkdown(
    QTextDocument* document,
    const QString& markdown,
    const RenderOptions& options)
{
    if (!document) {
        return;
    }
    document->setBaseUrl(options.baseUrl);
    QString source =
        sanitizeHighlightTags(
            sanitizeQtMarkdown(markdown, options));

    struct HighlightFormat {
        QString body;
        QColor background;
        QColor foreground;
    };
    QVector<HighlightFormat> highlights;
    static const QRegularExpression markedSpan(
        QStringLiteral("<mark\\b([^>]*)>(.*?)</mark\\s*>"),
        QRegularExpression::CaseInsensitiveOption
            | QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression backgroundStyle(
        QStringLiteral("background-color:(#[0-9a-f]{6})"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression foregroundStyle(
        QStringLiteral("(?:^|;)\\s*color:(#[0-9a-f]{6})"),
        QRegularExpression::CaseInsensitiveOption);
    auto spans = markedSpan.globalMatch(source);
    while (spans.hasNext()) {
        const QRegularExpressionMatch span = spans.next();
        const QRegularExpressionMatch background =
            backgroundStyle.match(span.captured(1));
        const QRegularExpressionMatch foreground =
            foregroundStyle.match(span.captured(1));
        HighlightFormat highlight;
        highlight.body = span.captured(2);
        highlight.background = QColor(
            background.hasMatch()
                ? background.captured(1)
                : QStringLiteral("#d9b44a"));
        highlight.foreground = QColor(
            foreground.hasMatch()
                ? foreground.captured(1)
                : QStringLiteral("#111827"));
        if (!highlight.body.isEmpty()) {
            highlights.append(highlight);
        }
    }
    source.remove(QRegularExpression(
        QStringLiteral("<mark\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption));
    source.remove(QRegularExpression(
        QStringLiteral("</mark\\s*>"),
        QRegularExpression::CaseInsensitiveOption));
    document->setMarkdown(
        source,
        QTextDocument::MarkdownDialectGitHub);

    int searchPosition = 0;
    const QString plainText = document->toPlainText();
    for (const HighlightFormat& highlight : highlights) {
        QTextDocument fragment;
        fragment.setMarkdown(
            highlight.body,
            QTextDocument::MarkdownDialectGitHub);
        const QString visibleText =
            fragment.toPlainText().trimmed();
        if (visibleText.isEmpty()) {
            continue;
        }
        const int start =
            plainText.indexOf(visibleText, searchPosition);
        if (start < 0) {
            continue;
        }
        QTextCursor cursor(document);
        cursor.setPosition(start);
        cursor.setPosition(
            start + visibleText.size(),
            QTextCursor::KeepAnchor);
        QTextCharFormat format;
        format.setBackground(highlight.background);
        format.setForeground(highlight.foreground);
        cursor.mergeCharFormat(format);
        searchPosition = start + visibleText.size();
    }
}


