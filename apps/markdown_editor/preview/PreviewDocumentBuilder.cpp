#include "PreviewDocumentBuilder.h"

#ifndef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
#include "QmlSyntaxHighlighter.h"
#endif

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
#include <QSet>
#include <QTextDocument>
#include <QUrl>
#include <QVector>

#include <algorithm>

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

QString fixedWebScrollbarCss()
{
    return QStringLiteral(
        "::-webkit-scrollbar{"
        "width:var(--nebula-scrollbar-width,10px);"
        "height:var(--nebula-scrollbar-height,10px);}"
        "::-webkit-scrollbar-thumb,"
        "::-webkit-scrollbar-thumb:hover{"
        "min-height:var(--nebula-scrollbar-min-length,28px);"
        "border:var(--nebula-scrollbar-border,2px) "
        "solid transparent;"
        "border-radius:var(--nebula-scrollbar-radius,8px);}");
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

QString removeTrailingContainerChildMargin(const QString& html)
{
    static const QRegularExpression closingContainer(
        QStringLiteral("</(?:blockquote|td)\\s*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression trailingChildClose(
        QStringLiteral(
            "</(p|ul|ol|pre|h[1-6]|table|blockquote)\\s*>"
            "\\s*$"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression marginBottom(
        QStringLiteral("(margin-bottom\\s*:\\s*)[^;\"]+"),
        QRegularExpression::CaseInsensitiveOption);

    struct Edit {
        int start;
        int end;
        QString replacement;
    };
    QVector<Edit> edits;
    auto containerMatches = closingContainer.globalMatch(html);
    while (containerMatches.hasNext()) {
        const QRegularExpressionMatch containerMatch =
            containerMatches.next();
        const QString beforeContainer =
            html.left(containerMatch.capturedStart());
        const QRegularExpressionMatch childClose =
            trailingChildClose.match(beforeContainer);
        if (!childClose.hasMatch()) {
            continue;
        }

        const QString tag = childClose.captured(1).toLower();
        const QRegularExpression tagToken(
            QStringLiteral("<(/?)(%1)\\b[^>]*>")
                .arg(QRegularExpression::escape(tag)),
            QRegularExpression::CaseInsensitiveOption);
        QVector<int> openingStarts;
        QVector<int> openingEnds;
        auto tokens = tagToken.globalMatch(
            html.left(childClose.capturedStart()));
        while (tokens.hasNext()) {
            const QRegularExpressionMatch token = tokens.next();
            if (token.captured(1) == QLatin1String("/")) {
                if (!openingStarts.isEmpty()) {
                    openingStarts.removeLast();
                    openingEnds.removeLast();
                }
            } else {
                openingStarts.append(token.capturedStart());
                openingEnds.append(token.capturedEnd());
            }
        }
        if (openingStarts.isEmpty()) {
            continue;
        }

        const int openingStart = openingStarts.last();
        const int openingEnd = openingEnds.last();
        QString opening = html.mid(
            openingStart, openingEnd - openingStart);
        const QRegularExpressionMatch margin =
            marginBottom.match(opening);
        if (!margin.hasMatch()) {
            continue;
        }
        opening.replace(
            margin.capturedStart(), margin.capturedLength(),
            margin.captured(1) + QStringLiteral("0"));
        edits.append({openingStart, openingEnd, opening});
    }

    std::sort(
        edits.begin(), edits.end(),
        [](const Edit& left, const Edit& right) {
            return left.start > right.start;
        });
    QString result = html;
    int previousStart = result.size();
    for (const Edit& edit : edits) {
        if (edit.start >= previousStart) {
            continue;
        }
        result.replace(
            edit.start, edit.end - edit.start, edit.replacement);
        previousStart = edit.start;
    }
    return result;
}

QString applyOpeningTagStyle(
    const QString& html,
    const QString& tag,
    const QString& style)
{
    const QRegularExpression pattern(
        QStringLiteral("<%1(\\s[^>]*)?>").arg(tag),
        QRegularExpression::CaseInsensitiveOption);
    QString result;
    int cursor = 0;
    auto matches = pattern.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += html.mid(cursor, match.capturedStart() - cursor);
        QString opening = match.captured();
        if (!opening.contains(QStringLiteral("style="),
                              Qt::CaseInsensitive)) {
            opening.chop(1);
            opening += QStringLiteral(" style=\"%1\">").arg(style);
        }
        result += opening;
        cursor = match.capturedEnd();
    }
    result += html.mid(cursor);
    return result;
}

QString blendColor(
    const QColor& foreground,
    const QColor& background,
    qreal amount)
{
    amount = qBound<qreal>(0.0, amount, 1.0);
    return QColor(
        qRound(background.red() * (1.0 - amount)
               + foreground.red() * amount),
        qRound(background.green() * (1.0 - amount)
               + foreground.green() * amount),
        qRound(background.blue() * (1.0 - amount)
               + foreground.blue() * amount)).name();
}

QString applyQtHighlightStyles(
    QString html,
    const QString& defaultBackground,
    const QColor& defaultText)
{
    static const QRegularExpression openingTag(
        QStringLiteral("<mark\\b([^>]*)>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression backgroundColor(
        QStringLiteral("background-color:(#[0-9a-f]{6})"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression foregroundColor(
        QStringLiteral("(?:^|;)\\s*color:(#[0-9a-f]{6})"),
        QRegularExpression::CaseInsensitiveOption);

    QString result;
    int cursor = 0;
    auto matches = openingTag.globalMatch(html);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        result += html.mid(cursor, match.capturedStart() - cursor);
        const QRegularExpressionMatch background =
            backgroundColor.match(match.captured(1));
        const QRegularExpressionMatch foreground =
            foregroundColor.match(match.captured(1));
        result += QStringLiteral(
            "<span style=\"background-color:%1;color:%2;"
            "padding-left:2px;padding-right:2px;\">")
            .arg(
                background.hasMatch()
                    ? background.captured(1)
                    : defaultBackground,
                foreground.hasMatch()
                    ? foreground.captured(1)
                    : defaultText.name());
        cursor = match.capturedEnd();
    }
    result += html.mid(cursor);
    result.replace(
        QRegularExpression(
            QStringLiteral("</mark\\s*>"),
            QRegularExpression::CaseInsensitiveOption),
        QStringLiteral("</span>"));
    return result;
}

QString enhanceQtRichText(
    const QString& source,
    const QColor& background,
    const QColor& text,
    const QColor& muted,
    const QColor& accent,
    const QColor& border,
    const QColor& codeBackground,
    const QColor& codeText,
    const QColor& quoteBackground,
    const QColor& tableHeader,
    const QColor& success,
    const QColor& warning,
    const QColor& error,
    const QString& family,
    const QString& monoFamily,
    const QString& bodySize)
{
    QString html = source;
    const QStringList headingSizes = {
        QStringLiteral("27px"), QStringLiteral("22px"),
        QStringLiteral("18px"), QStringLiteral("16px"),
        QStringLiteral("14px"), QStringLiteral("13px")
    };
    for (int level = 1; level <= 6; ++level) {
        const QString borderStyle = level == 1
            ? QStringLiteral(
                  "padding-bottom:5px;border-bottom-width:1px;"
                  "border-bottom-style:solid;"
                  "border-bottom-color:%1;")
                  .arg(border.name())
            : QString();
        const QString style =
            QStringLiteral(
                "margin-top:%1px;margin-bottom:8px;"
                "color:%2;font-family:'%3';"
                "font-size:%4;font-weight:600;%5")
                .arg(level == 1 ? 20 : 16)
                .arg(level <= 3 ? accent.name() : text.name(),
                     family,
                     headingSizes.at(level - 1),
                     borderStyle);
        html = applyOpeningTagStyle(
            html, QStringLiteral("h%1").arg(level), style);
    }

    const QString paragraphStyle =
        QStringLiteral(
            "margin-top:0;margin-bottom:10px;"
            "color:%1;font-family:'%2';font-size:%3;")
            .arg(text.name(), family, bodySize);
    html = applyOpeningTagStyle(
        html, QStringLiteral("p"), paragraphStyle);
    html = applyOpeningTagStyle(
        html, QStringLiteral("blockquote"),
        QStringLiteral(
            "margin-top:12px;margin-bottom:12px;"
            "padding-top:8px;padding-right:12px;"
            "padding-bottom:8px;padding-left:12px;"
            "border-left-width:3px;border-left-style:solid;"
            "border-left-color:%1;background-color:%2;color:%3;")
            .arg(accent.name(),
                 blendColor(accent, quoteBackground, 0.10),
                 muted.name()));

    html.replace(
        QStringLiteral("<table>"),
        QStringLiteral(
            "<table width=\"100%\" border=\"0\" cellspacing=\"0\" "
            "cellpadding=\"7\" style=\"width:100%;"
            "margin-top:12px;margin-bottom:12px;"
            "border-collapse:collapse;\">"),
        Qt::CaseInsensitive);
    html = applyOpeningTagStyle(
        html, QStringLiteral("th"),
        QStringLiteral(
            "padding-top:7px;padding-right:9px;"
            "padding-bottom:7px;padding-left:9px;"
            "border-width:1px;border-style:solid;"
            "border-color:%1;background-color:%2;"
            "color:%3;font-weight:700;")
            .arg(border.name(), tableHeader.name(), text.name()));
    html = applyOpeningTagStyle(
        html, QStringLiteral("td"),
        QStringLiteral(
            "padding-top:7px;padding-right:9px;"
            "padding-bottom:7px;padding-left:9px;"
            "border-width:1px;border-style:solid;"
            "border-color:%1;vertical-align:top;")
            .arg(border.name()));

    int rowIndex = 0;
    QString stripedRows;
    int rowCursor = 0;
    const QRegularExpression rowPattern(
        QStringLiteral("<tr>"),
        QRegularExpression::CaseInsensitiveOption);
    auto rowMatches = rowPattern.globalMatch(html);
    while (rowMatches.hasNext()) {
        const QRegularExpressionMatch match = rowMatches.next();
        stripedRows += html.mid(
            rowCursor, match.capturedStart() - rowCursor);
        const bool alternate = rowIndex++ % 2 == 0;
        stripedRows += alternate
            ? QStringLiteral("<tr bgcolor=\"%1\">")
                  .arg(blendColor(accent, background, 0.035))
            : QStringLiteral("<tr>");
        rowCursor = match.capturedEnd();
    }
    stripedRows += html.mid(rowCursor);
    html = stripedRows;

    const auto replaceAlertBlock =
        [&html, &background](
            const QString& kind,
            const QColor& color) {
            const QRegularExpression block(
                QStringLiteral(
                    "<div class=\"admonition-%1\">(.*?)</div>")
                    .arg(QRegularExpression::escape(kind)),
                QRegularExpression::DotMatchesEverythingOption
                    | QRegularExpression::CaseInsensitiveOption);
            const QString fill =
                blendColor(color, background, 0.10);
            html.replace(
                block,
                QStringLiteral(
                    "<table width=\"100%\" cellspacing=\"0\" "
                    "cellpadding=\"8\" style=\"width:100%;"
                    "margin-top:12px;margin-bottom:12px;\">"
                    "<tr><td bgcolor=\"%1\" style=\""
                    "background-color:%1;"
                    "border-width:1px;border-style:solid;"
                    "border-color:%2;"
                    "border-left-width:3px;"
                    "border-left-color:%3;\">\\1</td></tr></table>")
                    .arg(
                        fill,
                        blendColor(color, background, 0.28),
                        color.name()));
        };
    replaceAlertBlock(
        QStringLiteral("note"),
        QColor(QStringLiteral("#4493F8")));
    replaceAlertBlock(
        QStringLiteral("tip"),
        QColor(QStringLiteral("#3FB950")));
    replaceAlertBlock(
        QStringLiteral("important"),
        QColor(QStringLiteral("#A371F7")));
    replaceAlertBlock(
        QStringLiteral("warning"),
        QColor(QStringLiteral("#D29922")));
    replaceAlertBlock(
        QStringLiteral("caution"),
        QColor(QStringLiteral("#F85149")));

    const auto replaceAlertTitle =
        [&html, &family](
            const QString& label,
            const QString& color,
            const QString& marker) {
            const QRegularExpression title(
                QStringLiteral(
                    "<p(?=[^>]*class=\"admonition-title\")[^>]*>"
                    "\\s*%1\\s*</p>")
                    .arg(QRegularExpression::escape(label)),
                QRegularExpression::CaseInsensitiveOption);
            html.replace(
                title,
                QStringLiteral(
                    "<p style=\"margin-top:0;margin-bottom:7px;"
                    "color:%1;font-family:'%2';font-weight:700;\">"
                    "%3 %4</p>")
                    .arg(
                        color,
                        family,
                        marker,
                        label.toUpper()));
        };
    replaceAlertTitle(
        QStringLiteral("note"),
        QStringLiteral("#4493F8"),
        QStringLiteral("ⓘ"));
    replaceAlertTitle(
        QStringLiteral("tip"),
        QStringLiteral("#3FB950"),
        QStringLiteral("✓"));
    replaceAlertTitle(
        QStringLiteral("important"),
        QStringLiteral("#A371F7"),
        QStringLiteral("◆"));
    replaceAlertTitle(
        QStringLiteral("warning"),
        QStringLiteral("#D29922"),
        QStringLiteral("!"));
    replaceAlertTitle(
        QStringLiteral("caution"),
        QStringLiteral("#F85149"),
        QStringLiteral("×"));

    html = applyOpeningTagStyle(
        html, QStringLiteral("ul"),
        QStringLiteral(
            "margin-top:6px;margin-bottom:10px;"
            "margin-left:22px;"));
    html = applyOpeningTagStyle(
        html, QStringLiteral("ol"),
        QStringLiteral(
            "margin-top:6px;margin-bottom:10px;"
            "margin-left:24px;"));
    html = applyOpeningTagStyle(
        html, QStringLiteral("li"),
        QStringLiteral(
            "margin-top:3px;margin-bottom:3px;"
            "color:%1;font-family:'%2';font-size:%3;")
            .arg(text.name(), family, bodySize));
    html.replace(
        QRegularExpression(
            QStringLiteral(
                "<li(?=[^>]*class=\"task-list-item\")[^>]*>"),
            QRegularExpression::CaseInsensitiveOption),
        QStringLiteral(
            "<li class=\"task-list-item\" "
            "style=\"list-style-type:none;margin-left:-18px;"
            "margin-top:3px;margin-bottom:3px;\">"));
    html.replace(
        QStringLiteral(
            "<span class=\"task-checkbox is-checked\" "
            "data-task-checked=\"true\">"),
        QStringLiteral(
            "<span style=\"color:%1;font-weight:700;\">")
            .arg(success.name()));
    html.replace(
        QStringLiteral(
            "<span class=\"task-checkbox\" "
            "data-task-checked=\"false\">"),
        QStringLiteral(
            "<span style=\"color:%1;font-weight:700;\">")
            .arg(muted.name()));

    html = applyOpeningTagStyle(
        html, QStringLiteral("hr"),
        QStringLiteral(
            "margin-top:18px;margin-bottom:18px;"
            "border-top-width:1px;border-top-style:solid;"
            "border-top-color:%1;")
            .arg(border.name()));
    html = applyOpeningTagStyle(
        html, QStringLiteral("a"),
        QStringLiteral("color:%1;text-decoration:none;")
            .arg(accent.name()));
    html = applyOpeningTagStyle(
        html, QStringLiteral("strong"),
        QStringLiteral("font-weight:700;"));
    html = applyOpeningTagStyle(
        html, QStringLiteral("em"),
        QStringLiteral("font-style:italic;"));

    html = applyOpeningTagStyle(
        html, QStringLiteral("code"),
        QStringLiteral(
            "font-family:'%1';background-color:%2;"
            "color:%3;padding-left:3px;padding-right:3px;")
            .arg(monoFamily,
                 blendColor(accent, background, 0.06),
                 codeText.name()));

    const QRegularExpression codeBlock(
        QStringLiteral("<pre><code([^>]*)>(.*?)</code></pre>"),
        QRegularExpression::DotMatchesEverythingOption
            | QRegularExpression::CaseInsensitiveOption);
    QString codeBlocks;
    int codeCursor = 0;
    auto codeMatches = codeBlock.globalMatch(html);
    while (codeMatches.hasNext()) {
        const QRegularExpressionMatch match = codeMatches.next();
        codeBlocks += html.mid(
            codeCursor, match.capturedStart() - codeCursor);
        const QString attributes = match.captured(1);
        QString code = match.captured(2);
        QString info;
        const QRegularExpressionMatch infoMatch =
            QRegularExpression(
                QStringLiteral("data-info=\"([^\"]*)\""),
                QRegularExpression::CaseInsensitiveOption)
                .match(attributes);
        if (infoMatch.hasMatch()) {
            info = infoMatch.captured(1).toHtmlEscaped();
        }
        const QString language =
            info.section(QLatin1Char(' '), 0, 0);
        QTextDocument codeDocument;
        codeDocument.setHtml(
            QStringLiteral("<pre>%1</pre>").arg(code));
        const QString plainCode = codeDocument.toPlainText();
#ifndef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
        QmlSyntaxHighlighter::Palette palette;
        palette.foreground = codeText.name();
        palette.keyword = accent.name();
        palette.type = success.name();
        palette.string = success.name();
        palette.number = warning.name();
        palette.comment = muted.name();
        palette.function = accent.name();
        QString highlightedCode =
            QmlSyntaxHighlighter::highlight(
                plainCode, language, palette);
        const QString languageLabel =
            QmlSyntaxHighlighter::displayLanguage(language);
#else
        QString highlightedCode = plainCode.toHtmlEscaped();
        const QString languageLabel = language;
#endif
        const QString header = language.isEmpty()
            ? QString()
            : QStringLiteral(
                  "<p style=\"margin-top:10px;margin-bottom:0;"
                  "padding-top:5px;padding-right:9px;"
                  "padding-bottom:5px;padding-left:9px;"
                  "background-color:%1;color:%2;"
                  "border-width:1px;border-style:solid;"
                  "border-bottom-style:none;"
                  "font-family:'%3';font-size:11px;\">%4</p>")
                  .arg(tableHeader.name(), muted.name(), family,
                       languageLabel);

        const QRegularExpression highlighted(
            QStringLiteral("\\{([0-9,\\- ]+)\\}"));
        const QRegularExpressionMatch highlightedMatch =
            highlighted.match(info);
        QSet<int> highlightedLines;
        if (highlightedMatch.hasMatch()) {
            const QStringList ranges =
                highlightedMatch.captured(1).split(
                    QLatin1Char(','), Qt::SkipEmptyParts);
            for (const QString& range : ranges) {
                const QString trimmed = range.trimmed();
                const int dash = trimmed.indexOf(QLatin1Char('-'));
                bool firstOk = false;
                const int first = dash >= 0
                    ? trimmed.left(dash).toInt(&firstOk)
                    : trimmed.toInt(&firstOk);
                if (!firstOk) {
                    continue;
                }
                int last = first;
                if (dash >= 0) {
                    bool lastOk = false;
                    last = trimmed.mid(dash + 1).toInt(&lastOk);
                    if (!lastOk) {
                        last = first;
                    }
                }
                for (int line = qMin(first, last);
                     line <= qMax(first, last); ++line) {
                    highlightedLines.insert(line);
                }
            }
        }
        if (!highlightedLines.isEmpty()) {
            QStringList lines = highlightedCode.split(
                QStringLiteral("<br>"), Qt::KeepEmptyParts);
            for (int line = 0; line < lines.size(); ++line) {
                if (highlightedLines.contains(line + 1)
                    && !lines.at(line).isEmpty()) {
                    lines[line] = QStringLiteral(
                        "<span style=\"background-color:%1;\">%2</span>")
                        .arg(
                            blendColor(accent, background, 0.16),
                            lines.at(line));
                }
            }
            highlightedCode = lines.join(QStringLiteral("<br>"));
        }
        codeBlocks += header
            + QStringLiteral(
                "<pre style=\"margin-top:0;margin-bottom:12px;"
                "padding-top:10px;padding-right:12px;"
                "padding-bottom:10px;padding-left:12px;"
                "background-color:%1;color:%2;"
                "border-width:1px;border-style:solid;"
                "border-color:%3;font-family:'%4';"
                "font-size:12px;white-space:pre-wrap;\">%5</pre>")
                  .arg(
                      codeBackground.name(), codeText.name(),
                      border.name(), monoFamily,
                      highlightedCode);
        codeCursor = match.capturedEnd();
    }
    codeBlocks += html.mid(codeCursor);
    html = codeBlocks;

    html = applyQtHighlightStyles(
        html, blendColor(accent, background, 0.22), text);

    const QRegularExpression equation(
        QStringLiteral("<x-equation([^>]*)>(.*?)</x-equation>"),
        QRegularExpression::DotMatchesEverythingOption
            | QRegularExpression::CaseInsensitiveOption);
    html.replace(
        equation,
        QStringLiteral(
            "<span style=\"font-family:'%1';"
            "background-color:%2;color:%3;"
            "padding-left:3px;padding-right:3px;\">%4</span>")
            .arg(
                monoFamily,
                blendColor(accent, background, 0.06),
                codeText.name(),
                QStringLiteral("\\2")));

    html.replace(
        QStringLiteral("<section class=\"footnotes\">"),
        QStringLiteral(
            "<div style=\"margin-top:24px;"
            "padding-top:10px;border-top-width:1px;"
            "border-top-style:solid;border-top-color:%1;"
            "color:%2;font-size:90%;\">")
            .arg(border.name(), muted.name()));
    html.replace(
        QStringLiteral("</section>"),
        QStringLiteral("</div>"),
        Qt::CaseInsensitive);

    const QRegularExpression imageParagraph(
        QStringLiteral("<p[^>]*><img\\b([^>]*)></p>"),
        QRegularExpression::CaseInsensitiveOption);
    QString images;
    int imageCursor = 0;
    auto imageMatches = imageParagraph.globalMatch(html);
    while (imageMatches.hasNext()) {
        const QRegularExpressionMatch match = imageMatches.next();
        images += html.mid(
            imageCursor, match.capturedStart() - imageCursor);
        QString attributes = match.captured(1);
        const QRegularExpression titlePattern(
            QStringLiteral("title=\"([^\"]*)\""),
            QRegularExpression::CaseInsensitiveOption);
        const QRegularExpressionMatch titleMatch =
            titlePattern.match(attributes);
        QString caption;
        int width = 0;
        int height = 0;
        if (titleMatch.hasMatch()) {
            const QString title = titleMatch.captured(1);
            const QStringList parts =
                title.split(QLatin1Char('|'));
            if (!parts.isEmpty()) {
                caption = parts.first().trimmed();
            }
            const QString dimensions = parts.size() > 1
                ? parts.last().trimmed() : title.trimmed();
            const QRegularExpression sizePattern(
                QStringLiteral("^(\\d+)\\s*[xX×]\\s*(\\d+)$"));
            const QRegularExpressionMatch sizeMatch =
                sizePattern.match(dimensions);
            if (sizeMatch.hasMatch()) {
                width = sizeMatch.captured(1).toInt();
                height = sizeMatch.captured(2).toInt();
            }
            if (caption == dimensions) {
                caption.clear();
            }
        }
        if (width > 0 && height > 0) {
            attributes += QStringLiteral(
                " width=\"%1\" height=\"%2\"")
                .arg(width).arg(height);
        }
        images += QStringLiteral(
            "<p style=\"margin-top:10px;margin-bottom:%1;"
            "text-align:left;\"><img%2></p>")
            .arg(
                caption.isEmpty()
                    ? QStringLiteral("12px")
                    : QStringLiteral("4px"),
                attributes);
        if (!caption.isEmpty()) {
            images += QStringLiteral(
                "<p style=\"margin-top:0;margin-bottom:14px;"
                "color:%1;font-size:90%;\">%2</p>")
                .arg(muted.name(), caption.toHtmlEscaped());
        }
        imageCursor = match.capturedEnd();
    }
    images += html.mid(imageCursor);
    // 引用块/提示块已有内边距，去掉最后一个子块的下外边距，避免多出一行空白。
    return removeTrailingContainerChildMargin(images);
}
} // namespace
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
    QString document = qtDocument(html, false);
    document = injectBackgroundLayer(
        document, embedBackgroundImage);
    document.replace(
        QStringLiteral("</head>"),
        QStringLiteral(
            "<style>"
            ".markdown-content{"
            "max-width:900px!important;"
            "margin:0 auto!important;"
            "padding:0 56px 32px 56px!important;}"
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
            ".markdown-content table{display:table;width:100%;"
            "min-width:0;max-width:100%;table-layout:fixed;"
            "overflow-x:visible;}"
            ".markdown-content th,.markdown-content td{"
            "white-space:normal;overflow-wrap:anywhere;"
            "word-break:break-word;}"
            ".markdown-image-overlay{overflow:hidden;touch-action:none;}"
            ".markdown-image-overlay>img{max-width:92vw;max-height:88vh;"
            "transform-origin:center center;will-change:transform;"
            "cursor:grab;user-select:none;-webkit-user-select:none;"
            "-webkit-user-drag:none;touch-action:none;}"
            ".markdown-image-overlay>img.is-dragging{cursor:grabbing;}"
            ".markdown-image-toolbar{position:absolute;left:50%;bottom:18px;"
            "z-index:3;display:flex;align-items:center;gap:5px;"
            "padding:6px;border:1px solid rgba(255,255,255,.22);"
            "border-radius:11px;background:rgba(20,20,20,.86);"
            "box-shadow:0 8px 28px rgba(0,0,0,.36);"
            "transform:translateX(-50%);backdrop-filter:blur(12px);}"
            ".markdown-image-tool{min-width:34px;height:32px;padding:0 9px;"
            "border:0;border-radius:7px;background:transparent;color:#f2f2f2;"
            "font:14px/1 sans-serif;cursor:pointer;}"
            ".markdown-image-tool:hover{background:rgba(255,255,255,.14);}"
            ".markdown-image-tool:focus-visible,.markdown-image-close:focus-visible{"
            "outline:2px solid #84b4ff;outline-offset:2px;}"
            ".markdown-image-tool:disabled{opacity:.38;cursor:default;}"
            ".markdown-image-zoom-level{min-width:48px;color:#f2f2f2;"
            "font:12px/1 sans-serif;font-variant-numeric:tabular-nums;"
            "text-align:center;}"
            ".markdown-image-close{z-index:4;}"
            "@media (max-width:720px){"
            ".markdown-content{padding:20px 20px 28px 20px!important;}}")
            + fixedWebScrollbarCss()
            + QStringLiteral("</style></head>"));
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
    QString document = qtDocument(html, false);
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
            "padding:0 56px 32px 56px!important;}"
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
            ".markdown-content table{display:table;width:100%;"
            "min-width:0;max-width:100%;table-layout:fixed;"
            "overflow-x:visible;}"
            ".markdown-content th,.markdown-content td{"
            "white-space:normal;overflow-wrap:anywhere;"
            "word-break:break-word;}"
            "@media (max-width:720px){"
            ".markdown-content{padding:20px 20px 28px 20px!important;}}")
            + fixedWebScrollbarCss()
            + QStringLiteral("</style>"));
    const QString fastScript = loadTextResource(QStringLiteral(":/markdown-editor/resources/preview/web-fast.js"));
    document.replace(
        QStringLiteral("</body>"),
        fastScript + QStringLiteral("</body>"));
    return document;
}

QString PreviewDocumentBuilder::qtDocument(
    const QString& html, bool enhanceForRichText)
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
    const QString success = themeColor(
        QStringLiteral("appSuccess"), "#76D7B3").name();
    const QString warning = themeColor(
        QStringLiteral("appWarning"), "#D29922").name();
    const QString error = themeColor(
        QStringLiteral("appError"), "#F85149").name();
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
        enhanceForRichText
            ? QStringLiteral("padding:0 0 28px 0")
            : QStringLiteral("padding:0 32px 28px 32px"));
    document.replace(
        QStringLiteral("padding:8px 18px 24px 18px"),
        enhanceForRichText
            ? QStringLiteral("padding:0 0 24px 0")
            : QStringLiteral("padding:0 18px 24px 18px"));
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
    const QString body = enhanceForRichText
        ? enhanceQtRichText(
              html,
              QColor(background),
              QColor(text),
              QColor(muted),
              QColor(accent),
              QColor(border),
              QColor(codeBackground),
              QColor(codeText),
              QColor(quoteBackground),
              QColor(tableHeader),
              QColor(success),
              QColor(warning),
              QColor(error),
              family,
              monoFamily,
              bodySize)
        : html;
    document.replace(QStringLiteral("@HTML@"), body);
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
