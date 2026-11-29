#include "PreviewDocumentBuilder.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QColor>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>

namespace {
QColor themeColor(const QString& token, const char* fallback)
{
    return DesignThemeManager::instance()->color(
        token, QColor(QString::fromLatin1(fallback)));
}

QColor themeColor(const QString& token, const QColor& fallback)
{
    return DesignThemeManager::instance()->color(token, fallback);
}

bool isDarkTheme()
{
    return themeColor(
        QStringLiteral("appBackground"),
        "#0F1217").lightnessF() < 0.5;
}

QString loadTextResource(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}
}
QString PreviewDocumentBuilder::injectHeadingAnchors(
    const QString& html, int* nextHeadingIndex)
{
    static const QRegularExpression headingTag(
        QStringLiteral("<h([1-6])([^>]*)>"),
        QRegularExpression::CaseInsensitiveOption);
    QString anchored;
    int cursor = 0;
    int headingIndex = nextHeadingIndex ? *nextHeadingIndex : 0;
    auto matches = headingTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        anchored += html.mid(cursor, match.capturedStart() - cursor);
        const QString anchor =
            QStringLiteral("md-heading-%1").arg(headingIndex++);
        QString tag = match.captured();
        tag.chop(1);
        tag += QStringLiteral(" id=\"%1\">").arg(anchor);
        anchored += QStringLiteral("<a name=\"%1\"></a>%2")
            .arg(anchor, tag);
        cursor = match.capturedEnd();
    }
    anchored += html.mid(cursor);
    if (nextHeadingIndex) {
        *nextHeadingIndex = headingIndex;
    }
    return anchored;
}


QString PreviewDocumentBuilder::webDocument(
    const QString& html)
{
    QString document = qtDocument(html);
    document.replace(
        QStringLiteral("</head>"),
        QStringLiteral(
            "<style>"
            ".code-toolbar-actions{display:flex;align-items:center;"
            "gap:4px;}"
            ".code-body{display:block;}"
            ".code-shell.is-collapsed .code-body{display:none;}"
            ".code-fold{white-space:nowrap;}"
            ".code-line{display:grid!important;"
            "grid-template-columns:2.8em 1.35em minmax(max-content,1fr);"
            "column-gap:6px;align-items:start;}"
            ".code-line::before{grid-column:1;width:auto!important;"
            "margin-right:0!important;}"
            ".code-line-fold-slot{grid-column:2;display:inline-flex;"
            "align-items:center;justify-content:center;"
            "user-select:none;-webkit-user-select:none;}"
            ".code-line-text{grid-column:3;min-width:max-content;"
            "white-space:pre;}"
            ".code-line-fold{display:inline-flex;align-items:center;"
            "justify-content:center;width:1.25em;height:1.35em;"
            "margin:0;padding:0;border:0;border-radius:3px;"
            "background:transparent;color:var(--md-muted);"
            "font-family:var(--md-code-font,'Consolas');"
            "font-size:11px;font-weight:700;line-height:1;"
            "vertical-align:-1px;cursor:pointer;opacity:.72;"
            "user-select:none;-webkit-user-select:none;}"
            ".code-line-fold:hover{background:rgba(127,127,127,.14);"
            "color:var(--md-text);opacity:1;}"
            ".code-line-fold:focus-visible{outline:1px solid "
            "var(--md-accent);}"
            ".code-line.is-fold-hidden{display:none!important;}"
            ".code-fold-summary{display:none;margin-left:7px;"
            "padding:0 6px;border-radius:4px;"
            "background:rgba(127,127,127,.12);color:var(--md-muted);"
            "font-size:.9em;font-style:italic;}"
            ".code-line.is-fold-start-collapsed .code-fold-summary{"
            "display:inline-block;}"
            ".code-shell code.hljs{color:var(--md-text);}"
            ".hljs-comment,.hljs-quote{color:#8b98aa;"
            "font-style:italic;}"
            ".hljs-tag,.hljs-punctuation{color:#718096;}"
            ".hljs-name{color:#4f8cff;font-weight:600;}"
            ".hljs-attr,.hljs-property{color:#b47ee5;}"
            ".hljs-string,.hljs-template-variable,.hljs-regexp{"
            "color:#d19a66;}"
            ".hljs-number{color:#2aa198;}"
            ".hljs-literal,.hljs-symbol{color:#c678dd;}"
            ".hljs-keyword,.hljs-selector-tag,.hljs-built_in{"
            "color:#4f8cff;}"
            ".hljs-meta,.hljs-doctag{color:#e06c75;}"
            ".hljs-title,.hljs-function,.hljs-section{"
            "color:#61afef;font-weight:600;}"
            ".hljs-variable,.hljs-template-tag{color:#e5c07b;}"
            ".hljs-type,.hljs-selector-class{color:#56b6c2;}"
            "@media print{.code-shell.is-collapsed .code-body{"
            "display:block!important;}}"
            "</style></head>"));
    document.replace(
        QStringLiteral("<head>"),
        QStringLiteral(
            "<head><meta http-equiv=\"Content-Security-Policy\" "
            "content=\"default-src 'none'; img-src file: data:; "
            "style-src 'unsafe-inline' qrc:; "
            "script-src 'unsafe-inline' qrc:; "
            "font-src qrc: data:;\">"
            "<link rel=\"stylesheet\" "
            "href=\"qrc:///webvendor/katex/katex.min.css\">"));
    const QString enhancementScript = loadTextResource(QStringLiteral(":/markdown-editor/resources/preview/web-enhancement.js"));
    document.replace(
        QStringLiteral("</body>"),
        enhancementScript + QStringLiteral("</body>"));
    return document;
}

QString PreviewDocumentBuilder::fastWebDocument(
    const QString& html)
{
    QString document = qtDocument(html);
    document.replace(
        QStringLiteral("<head>"),
        QStringLiteral(
            "<head><meta http-equiv=\"Content-Security-Policy\" "
            "content=\"default-src 'none'; img-src file: data:; "
            "style-src 'unsafe-inline' qrc:; "
            "script-src 'unsafe-inline' qrc:; "
            "font-src qrc: data:;\">"));
    document.replace(
        QStringLiteral("</style>"),
        QStringLiteral(
            "x-equation{font-family:'Consolas','Microsoft YaHei UI',monospace;"
            "white-space:normal;}"
            "x-equation[type=\"display\"]{display:block;white-space:pre-wrap;"
            "margin:12px 0;}"
            ".markdown-content table{display:block;overflow-x:auto;"
            "max-width:100%;}"
            "</style>"));
    const QString fastScript = loadTextResource(QStringLiteral(":/markdown-editor/resources/preview/web-fast.js"));
    document.replace(
        QStringLiteral("</body>"),
        fastScript + QStringLiteral("</body>"));
    return document;
}

QString PreviewDocumentBuilder::qtDocument(const QString& html)
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    const QString background = themeColor(
        QStringLiteral("appSurface"), "#181D24").name();
    const QString text = themeColor(
        QStringLiteral("appText"), "#E8EDF5").name();
    const QString muted = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8").name();
    const QString accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF").name();
    const QString border = themeColor(
        QStringLiteral("appBorder"), "#344052").name();
    const QString codeBackground = themeColor(
        QStringLiteral("appCodeSurface"), "#111827").name();
    const QString codeText = themeColor(
        QStringLiteral("appCodeText"), "#F9A8D4").name();
    const QString quoteBackground = themeColor(
        QStringLiteral("appSurfaceRaised"), "#202833").name();
    const QString tableHeader = themeColor(
        QStringLiteral("appSurfaceRaised"), "#202833").name();
    const QString scrollbar = themeColor(
        QStringLiteral("appScrollbar"), border).name();
    const QString scrollbarHover = themeColor(
        QStringLiteral("appScrollbarHover"), accent).name();
    const QString family = theme->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    const QString monoFamily = theme->stringValue(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"));
    const QString bodySize = theme->stringValue(
        QStringLiteral("typography.sizeBody"), QStringLiteral("10pt"));

    // QTextDocument supports a practical subset of CSS. These rules keep the
    // preview readable without introducing a WebEngine dependency here.
    QString document = loadTextResource(QStringLiteral(":/markdown-editor/resources/preview/qt-template.html"));

    document.replace(QStringLiteral("@BACKGROUND@"), background);
    document.replace(QStringLiteral("@TEXT@"), text);
    document.replace(QStringLiteral("@MUTED@"), muted);
    document.replace(QStringLiteral("@ACCENT@"), accent);
    document.replace(QStringLiteral("@BORDER@"), border);
    document.replace(QStringLiteral("@CODE_BG@"), codeBackground);
    document.replace(QStringLiteral("@CODE_TEXT@"), codeText);
    document.replace(QStringLiteral("@QUOTE_BG@"), quoteBackground);
    document.replace(QStringLiteral("@TABLE_HEADER@"), tableHeader);
    document.replace(QStringLiteral("@SCROLLBAR@"), scrollbar);
    document.replace(QStringLiteral("@SCROLLBAR_HOVER@"), scrollbarHover);
    document.replace(QStringLiteral("@FAMILY@"), family);
    document.replace(QStringLiteral("@MONO@"), monoFamily);
    document.replace(QStringLiteral("@BODY_SIZE@"), bodySize);
    document.replace(
        QStringLiteral("@DARK_MODE@"),
        isDarkTheme() ? QStringLiteral("1") : QStringLiteral("0"));
    document.replace(QStringLiteral("@HTML@"), html);
    return document;
}

QString PreviewDocumentBuilder::structuredSourceDocument(
    const QString& source,
    const QString& language,
    const QString& diagnostic,
    bool valid)
{
    const QString safeLanguage = language.toHtmlEscaped();
    const QString statusClass =
        valid ? QStringLiteral("is-valid")
              : QStringLiteral("is-error");
    const QString body = QStringLiteral(
        "<style>"
        ".structured-source-header{display:flex;align-items:center;gap:10px;"
        "margin:0 0 14px 0;padding:9px 12px;border:1px solid var(--md-border);"
        "border-radius:8px;background:var(--md-surface);}"
        ".structured-source-language{font-weight:700;"
        "font-family:var(--md-mono);color:var(--md-accent);}"
        ".structured-source-status{font-size:0.9em;margin-left:10px;"
        "color:var(--md-muted);}"
        ".structured-source-status.is-valid{color:#76d7b3;}"
        ".structured-source-status.is-error{color:#fda4af;}"
        ".structured-source-preview pre{min-width:0;}"
        "</style>"
        "<div class=\"structured-source-preview\">"
        "<div class=\"structured-source-header\">"
        "<span class=\"structured-source-language\">%1</span>"
        "<span class=\"structured-source-status %2\">%3</span>"
        "</div>"
        "<pre><code class=\"language-%4\">%5</code></pre>"
        "</div>")
        .arg(
            language.toUpper().toHtmlEscaped(),
            statusClass,
            diagnostic.toHtmlEscaped(),
            safeLanguage,
            source.toHtmlEscaped());
    return webDocument(body);
}
