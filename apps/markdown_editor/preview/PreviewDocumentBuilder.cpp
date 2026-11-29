#include "PreviewDocumentBuilder.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QColor>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QRegularExpression>
#include <QSize>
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

QString PreviewDocumentBuilder::qmlFragment(
    const QString& html, int qmlViewportWidth)
{
    static const QRegularExpression imageTag(
        QStringLiteral("<img\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression sourceAttribute(
        QStringLiteral("\\bsrc\\s*=\\s*(['\"])(.*?)\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression widthAttribute(
        QStringLiteral("\\s+width\\s*=\\s*(['\"]).*?\\1"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression heightAttribute(
        QStringLiteral("\\s+height\\s*=\\s*(['\"]).*?\\1"),
        QRegularExpression::CaseInsensitiveOption);

    const int availableWidth = qMax(180, qmlViewportWidth - 64);
    QString result;
    int cursor = 0;
    auto matches = imageTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += html.mid(cursor, match.capturedStart() - cursor);
        cursor = match.capturedEnd();

        const QRegularExpressionMatch sourceMatch =
            sourceAttribute.match(match.captured());
        const QUrl imageUrl(sourceMatch.hasMatch()
                                ? sourceMatch.captured(2) : QString());
        QImage image(imageUrl.isLocalFile() ? imageUrl.toLocalFile() : QString());
        if (image.isNull()) {
            result += match.captured();
            continue;
        }

        const QSize scaled = image.size().scaled(
            QSize(availableWidth, 2000), Qt::KeepAspectRatio);
        QString tag = match.captured();
        tag.remove(widthAttribute);
        tag.remove(heightAttribute);
        tag.chop(1);
        tag += QStringLiteral(" width=\"%1\" height=\"%2\">")
            .arg(scaled.width())
            .arg(scaled.height());
        result += tag;
    }
    result += html.mid(cursor);
    return result;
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
