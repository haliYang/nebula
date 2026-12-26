#include "QmlMarkdownFormatter.h"

#include "QmlSyntaxHighlighter.h"
#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include <QHash>
#include <QRegularExpression>

namespace {
QString themeColor(const QString& token, const QString& fallback)
{
    return DesignThemeManager::instance()->color(token, QColor(fallback))
        .name(QColor::HexRgb);
}

QString themeText(const QString& token, const QString& fallback)
{
    return DesignThemeManager::instance()->stringValue(token, fallback);
}

QString styleAttribute(const QString& style)
{
    return QStringLiteral(" style=\"%1\"").arg(style);
}

QString scriptText(const QString& value, bool superscript)
{
    static const QHash<QChar, QChar> superscripts = {
        {QLatin1Char('0'), QChar(0x2070)},
        {QLatin1Char('1'), QChar(0x00B9)},
        {QLatin1Char('2'), QChar(0x00B2)},
        {QLatin1Char('3'), QChar(0x00B3)},
        {QLatin1Char('4'), QChar(0x2074)},
        {QLatin1Char('5'), QChar(0x2075)},
        {QLatin1Char('6'), QChar(0x2076)},
        {QLatin1Char('7'), QChar(0x2077)},
        {QLatin1Char('8'), QChar(0x2078)},
        {QLatin1Char('9'), QChar(0x2079)},
        {QLatin1Char('+'), QChar(0x207A)},
        {QLatin1Char('-'), QChar(0x207B)},
        {QLatin1Char('='), QChar(0x207C)},
        {QLatin1Char('('), QChar(0x207D)},
        {QLatin1Char(')'), QChar(0x207E)},
        {QLatin1Char('n'), QChar(0x207F)},
        {QLatin1Char('i'), QChar(0x2071)}
    };
    static const QHash<QChar, QChar> subscripts = {
        {QLatin1Char('0'), QChar(0x2080)},
        {QLatin1Char('1'), QChar(0x2081)},
        {QLatin1Char('2'), QChar(0x2082)},
        {QLatin1Char('3'), QChar(0x2083)},
        {QLatin1Char('4'), QChar(0x2084)},
        {QLatin1Char('5'), QChar(0x2085)},
        {QLatin1Char('6'), QChar(0x2086)},
        {QLatin1Char('7'), QChar(0x2087)},
        {QLatin1Char('8'), QChar(0x2088)},
        {QLatin1Char('9'), QChar(0x2089)},
        {QLatin1Char('+'), QChar(0x208A)},
        {QLatin1Char('-'), QChar(0x208B)},
        {QLatin1Char('='), QChar(0x208C)},
        {QLatin1Char('('), QChar(0x208D)},
        {QLatin1Char(')'), QChar(0x208E)},
        {QLatin1Char('a'), QChar(0x2090)},
        {QLatin1Char('e'), QChar(0x2091)},
        {QLatin1Char('i'), QChar(0x1D62)},
        {QLatin1Char('j'), QChar(0x2C7C)},
        {QLatin1Char('o'), QChar(0x2092)},
        {QLatin1Char('r'), QChar(0x1D63)},
        {QLatin1Char('u'), QChar(0x1D64)},
        {QLatin1Char('v'), QChar(0x1D65)},
        {QLatin1Char('x'), QChar(0x2093)}
    };
    const QHash<QChar, QChar>& map = superscript ? superscripts : subscripts;
    QString result;
    result.reserve(value.size());
    for (const QChar character : value) {
        result += map.contains(character)
            ? map.value(character) : character;
    }
    return result;
}

void replaceScripts(QString& formula)
{
    static const QRegularExpression braced(
        QStringLiteral("([_^])\\{([^{}]+)\\}"));
    for (int pass = 0; pass < 4; ++pass) {
        const auto matches = braced.globalMatch(formula);
        if (!matches.hasNext()) {
            break;
        }
        QString result;
        int cursor = 0;
        auto iterator = matches;
        while (iterator.hasNext()) {
            const auto match = iterator.next();
            result += formula.mid(cursor, match.capturedStart() - cursor);
            result += scriptText(
                match.captured(2), match.captured(1) == QStringLiteral("^"));
            cursor = match.capturedEnd();
        }
        result += formula.mid(cursor);
        formula = result;
    }

    static const QRegularExpression single(
        QStringLiteral("([_^])([0-9A-Za-z])"));
    const auto matches = single.globalMatch(formula);
    QString result;
    int cursor = 0;
    auto iterator = matches;
    while (iterator.hasNext()) {
        const auto match = iterator.next();
        result += formula.mid(cursor, match.capturedStart() - cursor);
        result += scriptText(
            match.captured(2), match.captured(1) == QStringLiteral("^"));
        cursor = match.capturedEnd();
    }
    result += formula.mid(cursor);
    formula = result;
}

QString protectInlineOrderedListMarkers(const QString& markdown)
{
    // inlineHtml() receives text extracted from headings, table cells and
    // other already-classified blocks. A leading "2. " in that text is
    // literal content, not a new ordered list. Escape it so block parsing
    // cannot turn the heading into an <ol> whose start value Qt RichText
    // ignores.
    static const QRegularExpression marker(
        QStringLiteral(
            "(^|\\r?\\n)([ \\t]{0,3}\\d{1,9})([.)])([ \\t]+)"));
    const auto matches = marker.globalMatch(markdown);
    if (!matches.hasNext()) {
        return markdown;
    }

    QString protectedMarkdown;
    int cursor = 0;
    auto iterator = matches;
    while (iterator.hasNext()) {
        const QRegularExpressionMatch match = iterator.next();
        protectedMarkdown += markdown.mid(
            cursor, match.capturedStart() - cursor);
        protectedMarkdown += match.captured(1);
        protectedMarkdown += match.captured(2);
        protectedMarkdown += QLatin1Char('\\');
        protectedMarkdown += match.captured(3);
        protectedMarkdown += match.captured(4);
        cursor = match.capturedEnd();
    }
    protectedMarkdown += markdown.mid(cursor);
    return protectedMarkdown;
}
}

namespace QmlMarkdownFormatter {

QString inlineHtml(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options)
{
    if (markdown.isEmpty()) {
        return QString();
    }

    QString html = MarkdownRenderer::toHtml(
        protectInlineOrderedListMarkers(markdown), options);
    const QString mono = themeText(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas")).toHtmlEscaped();
    const QString codeBackground = themeColor(
        QStringLiteral("appCodeSurface"), QStringLiteral("#0B0F14"));
    const QString codeText = themeColor(
        QStringLiteral("appCodeText"), QStringLiteral("#D8E1EF"));
    const QString accent = themeColor(
        QStringLiteral("appAccent"), QStringLiteral("#84B4FF"));
    const QString title = themeColor(
        QStringLiteral("appText"), QStringLiteral("#E8EDF5"));
    const QString muted = themeColor(
        QStringLiteral("appTextMuted"), QStringLiteral("#929CAD"));
    const QString success = themeColor(
        QStringLiteral("appSuccess"), QStringLiteral("#76D7B3"));

    // QTextDocument 对浏览器 CSS 只支持一个子集。使用 inline style，既能让
    // RichText 生效，也避免把可执行 CSS/脚本带入 QML 文本控件。
    html.replace(
        QStringLiteral("<code>"),
        QStringLiteral("<code%1>").arg(styleAttribute(
            QStringLiteral("font-family:'%1';background-color:%2;"
                           "color:%3;")
                .arg(mono, codeBackground, codeText))));
    html.replace(
        QStringLiteral("<a "),
        QStringLiteral("<a%1 ").arg(styleAttribute(
            QStringLiteral("color:%1;text-decoration:none;").arg(accent))));
    html.replace(
        QStringLiteral("<strong>"),
        QStringLiteral("<strong%1>").arg(styleAttribute(
            QStringLiteral("color:%1;font-weight:700;").arg(title))));
    html.replace(
        QStringLiteral("<em>"),
        QStringLiteral("<em%1>").arg(styleAttribute(
            QStringLiteral("color:%1;").arg(accent))));
    html.replace(
        QStringLiteral("<p>"),
        QStringLiteral("<p%1>").arg(styleAttribute(
            QStringLiteral("margin:0 0 8px 0;"))));
    html.replace(
        QStringLiteral("<kbd>"),
        QStringLiteral("<kbd%1>").arg(styleAttribute(
            QStringLiteral("font-family:'%1';background-color:%2;"
                           "color:%3;border:1px solid %4;")
                .arg(mono, codeBackground, codeText, muted))));
    static const QRegularExpression highlightOpening(
        QStringLiteral("<mark\\b([^>]*)>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression highlightBackground(
        QStringLiteral("background-color:(#[0-9a-f]{6})"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression highlightForeground(
        QStringLiteral("(?:^|;)\\s*color:(#[0-9a-f]{6})"),
        QRegularExpression::CaseInsensitiveOption);
    QString highlighted;
    int highlightCursor = 0;
    auto highlightMatches = highlightOpening.globalMatch(html);
    while (highlightMatches.hasNext()) {
        const QRegularExpressionMatch match = highlightMatches.next();
        highlighted += html.mid(
            highlightCursor,
            match.capturedStart() - highlightCursor);
        const QRegularExpressionMatch background =
            highlightBackground.match(match.captured(1));
        const QRegularExpressionMatch foreground =
            highlightForeground.match(match.captured(1));
        highlighted += QStringLiteral("<mark%1>").arg(
            styleAttribute(
                QStringLiteral("background-color:%1;color:%2;")
                    .arg(
                        background.hasMatch()
                            ? background.captured(1)
                            : QStringLiteral("#D9B44A"),
                        foreground.hasMatch()
                            ? foreground.captured(1)
                            : title)));
        highlightCursor = match.capturedEnd();
    }
    if (highlightCursor > 0) {
        highlighted += html.mid(highlightCursor);
        html = highlighted;
    }

    html.replace(
        QStringLiteral(
            "<span class=\"task-checkbox is-checked\" "
            "data-task-checked=\"true\">☑</span>"),
        QStringLiteral("<span%1>☑</span>").arg(styleAttribute(
            QStringLiteral("color:%1;font-weight:700;").arg(success))));
    html.replace(
        QStringLiteral(
            "<span class=\"task-checkbox\" "
            "data-task-checked=\"false\">☐</span>"),
        QStringLiteral("<span%1>☐</span>").arg(styleAttribute(
            QStringLiteral("color:%1;font-weight:700;").arg(accent))));

    static const QRegularExpression displayMath(
        QStringLiteral("<x-equation type=\"display\">(.*?)</x-equation>"),
        QRegularExpression::DotMatchesEverythingOption
            | QRegularExpression::CaseInsensitiveOption);
    QString displayResult;
    int displayCursor = 0;
    auto displayMatches = displayMath.globalMatch(html);
    while (displayMatches.hasNext()) {
        const auto match = displayMatches.next();
        displayResult +=
            html.mid(displayCursor, match.capturedStart() - displayCursor);
        displayResult += QStringLiteral(
            "<div align=\"center\"%1><span%2>%3</span></div>")
            .arg(styleAttribute(QStringLiteral("margin:10px 0;")),
                 styleAttribute(
                     QStringLiteral("font-family:'%1';color:%2;"
                                    "background-color:%3;font-weight:600;")
                         .arg(mono, accent, codeBackground)),
                 mathText(match.captured(1)).toHtmlEscaped());
        displayCursor = match.capturedEnd();
    }
    if (displayCursor > 0) {
        displayResult += html.mid(displayCursor);
        html = displayResult;
    }

    static const QRegularExpression inlineMath(
        QStringLiteral("<x-equation>(.*?)</x-equation>"),
        QRegularExpression::DotMatchesEverythingOption
            | QRegularExpression::CaseInsensitiveOption);
    QString inlineResult;
    int inlineCursor = 0;
    auto inlineMatches = inlineMath.globalMatch(html);
    while (inlineMatches.hasNext()) {
        const auto match = inlineMatches.next();
        inlineResult +=
            html.mid(inlineCursor, match.capturedStart() - inlineCursor);
        inlineResult += QStringLiteral("<span%1>%2</span>")
            .arg(styleAttribute(
                     QStringLiteral("font-family:'%1';color:%2;"
                                    "background-color:%3;")
                         .arg(mono, accent, codeBackground)),
                 mathText(match.captured(1)).toHtmlEscaped());
        inlineCursor = match.capturedEnd();
    }
    if (inlineCursor > 0) {
        inlineResult += html.mid(inlineCursor);
        html = inlineResult;
    }

    // 未识别的数学节点也至少保持源码可读，避免 RichText 把标签直接显示出来。
    html.replace(QStringLiteral("<x-equation>"), QString());
    html.replace(QStringLiteral("<x-equation type=\"display\">"),
                 QStringLiteral("<br>"));
    html.replace(QStringLiteral("</x-equation>"), QString());
    return html;
}

QString highlightedCode(const QString& code, const QString& language)
{
    QmlSyntaxHighlighter::Palette palette;
    palette.foreground = themeColor(
        QStringLiteral("appCodeText"), QStringLiteral("#D8E1EF"));
    palette.keyword = themeColor(
        QStringLiteral("appAccent"), QStringLiteral("#84B4FF"));
    palette.type = themeColor(
        QStringLiteral("appAccent"), QStringLiteral("#84B4FF"));
    palette.string = themeColor(
        QStringLiteral("appSuccess"), QStringLiteral("#76D7B3"));
    palette.number = themeColor(
        QStringLiteral("appError"), QStringLiteral("#FFAAA8"));
    palette.comment = themeColor(
        QStringLiteral("appTextMuted"), QStringLiteral("#929CAD"));
    palette.function = themeColor(
        QStringLiteral("appText"), QStringLiteral("#E8EDF5"));
    return QmlSyntaxHighlighter::highlight(code, language, palette);
}

QString mathText(const QString& source)
{
    QString formula = source;
    formula.remove(QRegularExpression(
        QStringLiteral("\\\\(?:left|right|quad|qquad)|\\\\[,!;:]")));

    static const QRegularExpression fraction(
        QStringLiteral("\\\\frac\\{([^{}]+)\\}\\{([^{}]+)\\}"));
    for (int pass = 0; pass < 6; ++pass) {
        const auto match = fraction.match(formula);
        if (!match.hasMatch()) {
            break;
        }
        formula.replace(match.capturedStart(), match.capturedLength(),
            QStringLiteral("(%1)/(%2)")
                .arg(match.captured(1), match.captured(2)));
    }

    replaceScripts(formula);
    static const QHash<QString, QString> commands = {
        {QStringLiteral("\\sum"), QStringLiteral("∑")},
        {QStringLiteral("\\prod"), QStringLiteral("∏")},
        {QStringLiteral("\\int"), QStringLiteral("∫")},
        {QStringLiteral("\\infty"), QStringLiteral("∞")},
        {QStringLiteral("\\cdot"), QStringLiteral("·")},
        {QStringLiteral("\\times"), QStringLiteral("×")},
        {QStringLiteral("\\pm"), QStringLiteral("±")},
        {QStringLiteral("\\le"), QStringLiteral("≤")},
        {QStringLiteral("\\ge"), QStringLiteral("≥")},
        {QStringLiteral("\\ne"), QStringLiteral("≠")},
        {QStringLiteral("\\approx"), QStringLiteral("≈")},
        {QStringLiteral("\\to"), QStringLiteral("→")},
        {QStringLiteral("\\rightarrow"), QStringLiteral("→")},
        {QStringLiteral("\\alpha"), QStringLiteral("α")},
        {QStringLiteral("\\beta"), QStringLiteral("β")},
        {QStringLiteral("\\gamma"), QStringLiteral("γ")},
        {QStringLiteral("\\delta"), QStringLiteral("δ")},
        {QStringLiteral("\\epsilon"), QStringLiteral("ε")},
        {QStringLiteral("\\theta"), QStringLiteral("θ")},
        {QStringLiteral("\\lambda"), QStringLiteral("λ")},
        {QStringLiteral("\\mu"), QStringLiteral("μ")},
        {QStringLiteral("\\pi"), QStringLiteral("π")},
        {QStringLiteral("\\sigma"), QStringLiteral("σ")},
        {QStringLiteral("\\phi"), QStringLiteral("φ")},
        {QStringLiteral("\\omega"), QStringLiteral("ω")},
        {QStringLiteral("\\Delta"), QStringLiteral("Δ")},
        {QStringLiteral("\\Sigma"), QStringLiteral("Σ")},
        {QStringLiteral("\\Omega"), QStringLiteral("Ω")}
    };
    for (auto iterator = commands.cbegin(); iterator != commands.cend();
         ++iterator) {
        formula.replace(iterator.key(), iterator.value());
    }
    formula.replace(QStringLiteral("\\sqrt"), QStringLiteral("√"));
    formula.remove(QLatin1Char('\\'));
    formula.replace(QStringLiteral("  "), QStringLiteral(" "));
    return formula.trimmed();
}

} // namespace QmlMarkdownFormatter
