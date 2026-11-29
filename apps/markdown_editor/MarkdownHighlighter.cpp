#include "MarkdownHighlighter.h"

#include <QRegularExpression>
#include <QTextDocument>

MarkdownHighlighter::MarkdownHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent)
{
    setDarkTheme(true);
}

void MarkdownHighlighter::setDarkTheme(bool dark)
{
    m_dark = dark;
    m_text = m_dark ? QColor(QStringLiteral("#dce5f0"))
                    : QColor(QStringLiteral("#273142"));
    m_accent = m_dark ? QColor(QStringLiteral("#7dd3fc"))
                      : QColor(QStringLiteral("#0369a1"));
    m_muted = m_dark ? QColor(QStringLiteral("#8fa1b7"))
                     : QColor(QStringLiteral("#64748b"));
    m_code = m_dark ? QColor(QStringLiteral("#f9a8d4"))
                    : QColor(QStringLiteral("#be185d"));
    m_string = m_dark ? QColor(QStringLiteral("#86efac"))
                      : QColor(QStringLiteral("#15803d"));
    m_codeBackground = m_dark ? QColor(QStringLiteral("#111827"))
                              : QColor(QStringLiteral("#f1f5f9"));
    rebuildFormats();
    rehighlight();
}

void MarkdownHighlighter::rebuildFormats()
{
    m_rules.clear();

    const QColor text = m_text;
    const QColor accent = m_accent;
    const QColor muted = m_muted;
    const QColor code = m_code;
    const QColor string = m_string;
    const QColor codeBackground = m_codeBackground;

    m_headingFormat = QTextCharFormat();
    m_headingFormat.setForeground(accent);
    m_headingFormat.setFontWeight(QFont::DemiBold);

    m_fenceFormat = QTextCharFormat();
    m_fenceFormat.setForeground(code);
    m_fenceFormat.setBackground(codeBackground);
    m_fenceFormat.setFontFixedPitch(true);

    m_quoteFormat = QTextCharFormat();
    m_quoteFormat.setForeground(muted);
    m_quoteFormat.setFontItalic(true);

    m_listMarkerFormat = QTextCharFormat();
    m_listMarkerFormat.setForeground(accent);
    m_listMarkerFormat.setFontWeight(QFont::DemiBold);

    QTextCharFormat headingMarkers;
    headingMarkers.setForeground(accent);
    headingMarkers.setFontWeight(QFont::Bold);
    m_rules.append({QRegularExpression(QStringLiteral("^\\s{0,3}#{1,6}(?=\\s)")),
                    headingMarkers});

    QTextCharFormat bold;
    bold.setForeground(text);
    bold.setFontWeight(QFont::Bold);
    m_rules.append({
        QRegularExpression(QStringLiteral("(\\*\\*|__)(?=\\S)(.+?)(?<=\\S)\\1")),
        bold
    });

    QTextCharFormat italic;
    italic.setForeground(text);
    italic.setFontItalic(true);
    m_rules.append({
        QRegularExpression(QStringLiteral("(?<!\\*)\\*(?=\\S)([^*\\n]+?)(?<=\\S)\\*(?!\\*)")),
        italic
    });
    m_rules.append({
        QRegularExpression(QStringLiteral("(?<!_)_(?=\\S)([^_\\n]+?)(?<=\\S)_(?!_)")),
        italic
    });

    QTextCharFormat strike;
    strike.setForeground(muted);
    strike.setFontStrikeOut(true);
    m_rules.append({
        QRegularExpression(QStringLiteral("~~(?=\\S)(.+?)(?<=\\S)~~")),
        strike
    });

    QTextCharFormat inlineCode;
    inlineCode.setForeground(code);
    inlineCode.setBackground(codeBackground);
    inlineCode.setFontFixedPitch(true);
    m_rules.append({
        QRegularExpression(QStringLiteral("`([^`\\n]+)`")),
        inlineCode
    });

    QTextCharFormat link;
    link.setForeground(accent);
    link.setFontUnderline(true);
    m_rules.append({
        QRegularExpression(QStringLiteral("\\[[^\\]\\n]+\\]\\([^\\)\\n]+\\)")),
        link
    });
    m_rules.append({
        QRegularExpression(QStringLiteral("\\bhttps?://[^\\s<>()]+")),
        link
    });

    QTextCharFormat taskMarker;
    taskMarker.setForeground(string);
    taskMarker.setFontWeight(QFont::DemiBold);
    m_rules.append({
        QRegularExpression(QStringLiteral("^\\s*[-*+]\\s+\\[[ xX]\\]")),
        taskMarker
    });

    QTextCharFormat horizontalRule;
    horizontalRule.setForeground(muted);
    horizontalRule.setFontWeight(QFont::Bold);
    m_rules.append({
        QRegularExpression(QStringLiteral("^\\s{0,3}((\\*\\s*){3,}|(-\\s*){3,}|(_\\s*){3,})$")),
        horizontalRule
    });
}

void MarkdownHighlighter::setThemePalette(
    const QColor& text,
    const QColor& accent,
    const QColor& muted,
    const QColor& code,
    const QColor& string,
    const QColor& codeBackground)
{
    if (m_text == text && m_accent == accent && m_muted == muted
        && m_code == code && m_string == string
        && m_codeBackground == codeBackground) {
        return;
    }
    m_text = text;
    m_accent = accent;
    m_muted = muted;
    m_code = code;
    m_string = string;
    m_codeBackground = codeBackground;
    rebuildFormats();
    rehighlight();
}

void MarkdownHighlighter::applyRule(const Rule& rule, const QString& text)
{
    auto matches = rule.expression.globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        setFormat(match.capturedStart(), match.capturedLength(), rule.format);
    }
}

void MarkdownHighlighter::highlightBlock(const QString& text)
{
    static constexpr int insideFenceState = 1;
    static const QRegularExpression listMarker(
        QStringLiteral("^\\s*(?:[-*+]|\\d+\\.)\\s+"));
    const QString trimmed = text.trimmed();

    if (previousBlockState() == insideFenceState) {
        setFormat(0, text.size(), m_fenceFormat);
        if (trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~"))) {
            setCurrentBlockState(0);
        } else {
            setCurrentBlockState(insideFenceState);
        }
        return;
    }

    if (trimmed.startsWith(QStringLiteral("```"))
        || trimmed.startsWith(QStringLiteral("~~~"))) {
        setCurrentBlockState(insideFenceState);
        setFormat(0, text.size(), m_fenceFormat);
        return;
    }

    setCurrentBlockState(0);

    if (trimmed.startsWith(QLatin1Char('#'))) {
        setFormat(0, text.size(), m_headingFormat);
    }

    if (trimmed.startsWith(QLatin1Char('>'))) {
        setFormat(0, text.size(), m_quoteFormat);
    }

    const QRegularExpressionMatch listMatch = listMarker.match(text);
    if (listMatch.hasMatch()) {
        setFormat(listMatch.capturedStart(), listMatch.capturedLength(),
                  m_listMarkerFormat);
    }

    for (const Rule& rule : m_rules) {
        applyRule(rule, text);
    }
}
