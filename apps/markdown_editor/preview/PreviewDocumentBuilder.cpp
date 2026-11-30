#include "PreviewDocumentBuilder.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QColor>
#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QRegularExpression>
#include <QUrl>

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

QString backgroundImageSource(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    QUrl url;
    if (path.startsWith(QStringLiteral(":/"))) {
        url = QUrl(QStringLiteral("qrc") + path);
    } else if (path.startsWith(QStringLiteral("qrc:/"))) {
        url = QUrl(path);
    } else {
        url = QUrl::fromLocalFile(path);
    }
    return url.toString(QUrl::FullyEncoded);
}

QString backgroundImageUrl(const QString& path)
{
    const QString source = backgroundImageSource(path);
    if (source.isEmpty()) {
        return QStringLiteral("none");
    }
    return QStringLiteral("url('%1')")
        .arg(source);
}

QString backgroundImageDataUrl(const QString& path)
{
    static QString cachedPath;
    static qint64 cachedModified = 0;
    static qint64 cachedSize = 0;
    static QString cachedData;
    const QFileInfo info(path);
    const qint64 modified =
        info.lastModified().toMSecsSinceEpoch();
    if (cachedPath == path
        && cachedModified == modified
        && cachedSize == info.size()) {
        return cachedData;
    }
    auto cache = [&](const QString& data) {
        cachedPath = path;
        cachedModified = modified;
        cachedSize = info.size();
        cachedData = data;
        return data;
    };
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return cache(QString());
    }
    const QString suffix =
        QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("svg")) {
        const QImage image(path);
        if (!image.isNull()) {
            QByteArray encoded;
            QBuffer buffer(&encoded);
            if (buffer.open(QIODevice::WriteOnly)
                && image.save(&buffer, "PNG")) {
                return cache(
                    QStringLiteral("data:image/png;base64,%1")
                        .arg(QString::fromLatin1(encoded.toBase64())));
            }
        }
    }
    const QString mimeType =
        suffix == QStringLiteral("svg")
            ? QStringLiteral("image/svg+xml")
            : (suffix == QStringLiteral("png")
                   ? QStringLiteral("image/png")
                   : (suffix == QStringLiteral("jpg")
                              || suffix == QStringLiteral("jpeg")
                          ? QStringLiteral("image/jpeg")
                          : QStringLiteral("application/octet-stream")));
    return cache(
        QStringLiteral("data:%1;base64,%2")
            .arg(mimeType,
                 QString::fromLatin1(file.readAll().toBase64())));
}

QString injectBackgroundLayer(
    QString document, bool embedBackgroundImage)
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    QColor bodyBackground = theme->hasBackgroundImage()
        ? themeColor(QStringLiteral("appInput"), "#111820")
        : themeColor(QStringLiteral("appSurface"), "#181D24");
    if (theme->hasBackgroundImage()) {
        bodyBackground.setAlpha(qBound(
            72, qRound(theme->panelOpacity() * 2.55), 235));
    }
    const QString bodyBase = theme->hasBackgroundImage()
        ? themeColor(
              QStringLiteral("appBackground"), "#0F1217").name()
        : themeColor(
              QStringLiteral("appSurface"), "#181D24").name();
    const QString imageSource = embedBackgroundImage
        ? backgroundImageDataUrl(theme->backgroundImagePath())
        : backgroundImageSource(theme->backgroundImagePath());
    const qreal imageOpacity = qBound(
        0.0, theme->backgroundImageOpacity() / 100.0, 1.0);
    const QString imageLayer = imageSource.isEmpty()
        ? QString()
        : QStringLiteral(
              "<img src=\"%1\" style=\"position:fixed;inset:0;"
              "width:100%;height:100%;object-fit:cover;"
              "pointer-events:none;z-index:0;opacity:%3;\">"
              "<div style=\"position:fixed;inset:0;pointer-events:none;"
              "background:%2;z-index:1;\"></div>")
              .arg(imageSource.toHtmlEscaped(),
                   cssColor(bodyBackground),
                   QString::number(imageOpacity, 'f', 3));
    document.replace(
        QStringLiteral("<body>"),
        QStringLiteral(
            "<body style=\"background-color:%1;background-image:none;\">%2"
            "<style>.markdown-content{position:relative;z-index:2;}</style>")
            .arg(bodyBase, imageLayer));
    return document;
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
    const QString& html, bool embedBackgroundImage)
{
    QString document = qtDocument(html);
    document = injectBackgroundLayer(
        document, embedBackgroundImage);
    document.replace(
        QStringLiteral("</head>"),
        QStringLiteral(
            "<style>"
            ".markdown-content{"
            "max-width:900px!important;"
            "margin:0 auto!important;"
            "padding:24px 40px 32px 40px!important;}"
            ".markdown-content>:first-child{margin-top:0!important;}"
            ".markdown-content>a:first-child+h1,"
            ".markdown-content>a:first-child+h2,"
            ".markdown-content>a:first-child+h3,"
            ".markdown-content>a:first-child+h4,"
            ".markdown-content>a:first-child+h5,"
            ".markdown-content>a:first-child+h6{"
            "margin-top:-8px!important;}"
            "mark{background:rgba(127,180,255,.26);"
            "color:var(--md-text);border-radius:3px;padding:0 2px;}"
            ".echarts-diagram{margin:16px 0;padding:8px;"
            "border:1px solid var(--md-border);border-radius:6px;"
            "background:var(--md-surface);min-height:280px;}"
            ".echarts-error-message{color:#ff8a80;font-weight:600;}"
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
            "@media (max-width:720px){"
            ".markdown-content{padding:20px 20px 28px 20px!important;}}"
            "</style></head>"));
    document.replace(
        QStringLiteral("<head>"),
        QStringLiteral(
            "<head><meta http-equiv=\"Content-Security-Policy\" "
            "content=\"default-src 'none'; img-src file: qrc: data:; "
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
    const QString& html, bool embedBackgroundImage)
{
    QString document = qtDocument(html);
    document = injectBackgroundLayer(
        document, embedBackgroundImage);
    document.replace(
        QStringLiteral("<head>"),
        QStringLiteral(
            "<head><meta http-equiv=\"Content-Security-Policy\" "
            "content=\"default-src 'none'; img-src file: qrc: data:; "
            "style-src 'unsafe-inline' qrc:; "
            "script-src 'unsafe-inline' qrc:; "
            "font-src qrc: data:;\">"));
    document.replace(
        QStringLiteral("</style>"),
        QStringLiteral(
            ".markdown-content{"
            "max-width:900px!important;"
            "margin:0 auto!important;"
            "padding:24px 40px 32px 40px!important;}"
            ".markdown-content>:first-child{margin-top:0!important;}"
            ".markdown-content>a:first-child+h1,"
            ".markdown-content>a:first-child+h2,"
            ".markdown-content>a:first-child+h3,"
            ".markdown-content>a:first-child+h4,"
            ".markdown-content>a:first-child+h5,"
            ".markdown-content>a:first-child+h6{"
            "margin-top:-8px!important;}"
            "mark{background:rgba(127,180,255,.26);"
            "color:var(--md-text);border-radius:3px;padding:0 2px;}"
            ".echarts-diagram{margin:16px 0;padding:8px;"
            "border:1px solid var(--md-border);border-radius:6px;"
            "background:var(--md-surface);min-height:280px;}"
            ".echarts-error-message{color:#ff8a80;font-weight:600;}"
            "x-equation{font-family:'Consolas','Microsoft YaHei UI',monospace;"
            "white-space:normal;}"
            "x-equation[type=\"display\"]{display:block;white-space:pre-wrap;"
            "margin:12px 0;}"
            ".markdown-content table{display:block;overflow-x:auto;"
            "max-width:100%;}"
            "@media (max-width:720px){"
            ".markdown-content{padding:20px 20px 28px 20px!important;}}"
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
    QColor backgroundColor = theme->hasBackgroundImage()
        ? themeColor(QStringLiteral("appInput"), "#111820")
        : themeColor(QStringLiteral("appSurface"), "#181D24");
    if (theme->hasBackgroundImage()) {
        backgroundColor.setAlpha(qBound(
            72, qRound(theme->panelOpacity() * 2.55), 235));
    }
    const QString background = cssColor(backgroundColor);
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

    document.replace(
        QStringLiteral("padding:8px 32px 28px 32px"),
        QStringLiteral("padding:0 32px 28px 32px"));
    document.replace(
        QStringLiteral("padding:8px 18px 24px 18px"),
        QStringLiteral("padding:0 18px 24px 18px"));
    document.replace(
        QStringLiteral(
            ".markdown-content>*{content-visibility:auto;"
            "contain-intrinsic-size:auto 48px;}"),
        QStringLiteral(
            ".markdown-content>*{content-visibility:auto;"
            "contain-intrinsic-size:auto 48px;}"
            ".markdown-content>a:first-child+h1,"
            ".markdown-content>a:first-child+h2,"
            ".markdown-content>a:first-child+h3,"
            ".markdown-content>a:first-child+h4,"
            ".markdown-content>a:first-child+h5,"
            ".markdown-content>a:first-child+h6{"
            "margin-top:-8px!important;}"));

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
    const QString baseBackground = theme->hasBackgroundImage()
        ? themeColor(
              QStringLiteral("appBackground"), "#0F1217").name()
        : backgroundColor.name();
    if (theme->hasBackgroundImage()) {
        const qreal imageOpacity = qBound(
            0.0, theme->backgroundImageOpacity() / 100.0, 1.0);
        QColor imageBase = themeColor(
            QStringLiteral("appBackground"), "#0F1217");
        imageBase.setAlpha(qRound((1.0 - imageOpacity) * 255.0));
        document.replace(
            QStringLiteral("</style>"),
            QStringLiteral(
                "body{background-color:%1;"
                "background-image:linear-gradient(%2,%2),"
                "linear-gradient(%3,%3),%4;"
                "background-size:auto,auto,cover;"
                "background-position:center;background-repeat:no-repeat;"
                "background-attachment:fixed;}</style>")
                .arg(baseBackground, background,
                     cssColor(imageBase),
                     backgroundImageUrl(
                         theme->backgroundImagePath())));
    } else {
        document.replace(
            QStringLiteral("</style>"),
            QStringLiteral(
                "body{background-color:%1;}</style>")
                .arg(baseBackground));
    }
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
