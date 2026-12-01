#include "MarkdownHighlighter.h"

#include <QFont>
#include <QSet>
#include <QTextBlock>
#include <QTextDocument>

namespace {
constexpr int kCodeStateBase = 100;

enum class CodeLanguage {
    Plain = 0,
    Cpp,
    Python,
    Json,
    Markup,
    Shell,
    Sql,
    Css
};

QColor mixColor(const QColor& first, const QColor& second, qreal amount)
{
    const qreal ratio = qBound<qreal>(0.0, amount, 1.0);
    return QColor(
        qRound(first.red() * (1.0 - ratio) + second.red() * ratio),
        qRound(first.green() * (1.0 - ratio) + second.green() * ratio),
        qRound(first.blue() * (1.0 - ratio) + second.blue() * ratio));
}

QColor withAlpha(QColor color, int alpha)
{
    color.setAlpha(qBound(0, alpha, 255));
    return color;
}

QTextCharFormat fixedFormat(const QTextCharFormat& base)
{
    QTextCharFormat result = base;
    result.setFontFixedPitch(true);
    return result;
}

CodeLanguage languageFromInfo(const QString& info)
{
    QString language = info.trimmed().toLower();
    language.remove(QRegularExpression(QStringLiteral("\\{.*\\}")));
    language = language.section(
        QRegularExpression(QStringLiteral("[\\s,]")), 0, 0);
    if (language == QStringLiteral("cpp")
        || language == QStringLiteral("c++")
        || language == QStringLiteral("cxx")
        || language == QStringLiteral("c")
        || language == QStringLiteral("h")
        || language == QStringLiteral("hpp")
        || language == QStringLiteral("qml")
        || language == QStringLiteral("javascript")
        || language == QStringLiteral("js")
        || language == QStringLiteral("typescript")
        || language == QStringLiteral("ts")
        || language == QStringLiteral("java")
        || language == QStringLiteral("csharp")
        || language == QStringLiteral("cs")
        || language == QStringLiteral("rust")
        || language == QStringLiteral("rs")
        || language == QStringLiteral("go")
        || language == QStringLiteral("cmake")) {
        return CodeLanguage::Cpp;
    }
    if (language == QStringLiteral("python")
        || language == QStringLiteral("py")) {
        return CodeLanguage::Python;
    }
    if (language == QStringLiteral("json")
        || language == QStringLiteral("jsonc")) {
        return CodeLanguage::Json;
    }
    if (language == QStringLiteral("html")
        || language == QStringLiteral("xml")
        || language == QStringLiteral("svg")
        || language == QStringLiteral("xhtml")) {
        return CodeLanguage::Markup;
    }
    if (language == QStringLiteral("bash")
        || language == QStringLiteral("sh")
        || language == QStringLiteral("shell")
        || language == QStringLiteral("powershell")
        || language == QStringLiteral("ps1")
        || language == QStringLiteral("bat")) {
        return CodeLanguage::Shell;
    }
    if (language == QStringLiteral("sql")) {
        return CodeLanguage::Sql;
    }
    if (language == QStringLiteral("css")
        || language == QStringLiteral("scss")
        || language == QStringLiteral("less")) {
        return CodeLanguage::Css;
    }
    return CodeLanguage::Plain;
}

bool isFenceLine(const QString& text)
{
    static const QRegularExpression fence(
        QStringLiteral("^\\s{0,3}(```+|~~~+)"));
    return fence.match(text).hasMatch();
}

bool isTableDelimiter(const QString& text)
{
    static const QRegularExpression delimiter(
        QStringLiteral(
            "^\\s*\\|?\\s*:?-{3,}:?\\s*"
            "(?:\\|\\s*:?-{3,}:?\\s*)+\\|?\\s*$"));
    return delimiter.match(text).hasMatch();
}

bool isSetextUnderline(const QString& text, int* level)
{
    static const QRegularExpression equals(
        QStringLiteral("^\\s{0,3}=+\\s*$"));
    static const QRegularExpression dashes(
        QStringLiteral("^\\s{0,3}-+\\s*$"));
    if (equals.match(text).hasMatch()) {
        if (level) {
            *level = 1;
        }
        return true;
    }
    if (dashes.match(text).hasMatch()) {
        if (level) {
            *level = 2;
        }
        return true;
    }
    return false;
}

bool isHorizontalRule(const QString& text)
{
    static const QRegularExpression rule(QStringLiteral(
        "^\\s{0,3}((\\*\\s*){3,}|(-\\s*){3,}|(_\\s*){3,})$"));
    return rule.match(text).hasMatch();
}

void setForeground(QTextCharFormat& format, const QColor& color)
{
    format.setForeground(color);
}
}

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
    m_border = mixColor(m_muted, m_text, 0.20);

    const qreal editorPointSize = document()
        && document()->defaultFont().pointSizeF() > 0
        ? document()->defaultFont().pointSizeF() : 10.0;
    const qreal headingSizes[] = {
        editorPointSize + 2.5,
        editorPointSize + 1.5,
        editorPointSize + 0.75,
        editorPointSize,
        editorPointSize,
        editorPointSize
    };
    const QColor headingColors[] = {
        m_accent,
        mixColor(m_accent, m_text, 0.22),
        m_text,
        m_text,
        m_muted,
        m_muted
    };
    const QFont::Weight headingWeights[] = {
        QFont::Bold,
        QFont::Bold,
        QFont::DemiBold,
        QFont::DemiBold,
        QFont::Medium,
        QFont::Medium
    };
    const QColor headingBackground =
        withAlpha(m_codeBackground, m_dark ? 34 : 26);
    for (int index = 0; index < 6; ++index) {
        m_headingFormats[index] = QTextCharFormat();
        setForeground(m_headingFormats[index], headingColors[index]);
        m_headingFormats[index].setFontWeight(headingWeights[index]);
        m_headingFormats[index].setFontPointSize(headingSizes[index]);
        m_headingFormats[index].setBackground(headingBackground);

        m_headingMarkers[index] = m_headingFormats[index];
        setForeground(m_headingMarkers[index],
                      index < 2 ? m_accent : m_muted);
    }

    m_setextUnderline = QTextCharFormat();
    setForeground(m_setextUnderline, m_accent);
    m_setextUnderline.setFontWeight(QFont::Bold);

    m_fenceDelimiter = QTextCharFormat();
    setForeground(m_fenceDelimiter, m_accent);
    m_fenceDelimiter.setBackground(withAlpha(m_codeBackground, 210));
    m_fenceDelimiter.setFontFixedPitch(true);
    m_fenceDelimiter.setFontWeight(QFont::DemiBold);

    m_fenceLanguage = QTextCharFormat();
    setForeground(m_fenceLanguage, m_string);
    m_fenceLanguage.setBackground(withAlpha(m_codeBackground, 210));
    m_fenceLanguage.setFontFixedPitch(true);
    m_fenceLanguage.setFontItalic(true);

    m_codeBase = QTextCharFormat();
    setForeground(m_codeBase, mixColor(m_text, m_code, 0.22));
    m_codeBase.setBackground(withAlpha(m_codeBackground, 245));
    m_codeBase.setFontFixedPitch(true);

    m_codeKeyword = fixedFormat(m_codeBase);
    setForeground(m_codeKeyword, m_accent);
    m_codeKeyword.setFontWeight(QFont::DemiBold);

    m_codeString = fixedFormat(m_codeBase);
    setForeground(m_codeString, m_string);

    m_codeNumber = fixedFormat(m_codeBase);
    setForeground(m_codeNumber, m_code);

    m_codeComment = fixedFormat(m_codeBase);
    setForeground(m_codeComment, m_muted);
    m_codeComment.setFontItalic(true);

    m_codeTag = fixedFormat(m_codeBase);
    setForeground(m_codeTag, m_code);
    m_codeTag.setFontWeight(QFont::DemiBold);

    m_quoteBlock = QTextCharFormat();
    m_quoteBlock.setBackground(withAlpha(m_codeBackground, m_dark ? 55 : 38));
    setForeground(m_quoteBlock, m_muted);
    m_quoteBlock.setFontItalic(true);

    m_quoteMarker = QTextCharFormat();
    setForeground(m_quoteMarker, m_accent);
    m_quoteMarker.setFontWeight(QFont::Bold);
    m_quoteMarker.setBackground(withAlpha(m_codeBackground, m_dark ? 55 : 38));

    m_listMarker = QTextCharFormat();
    setForeground(m_listMarker, m_accent);
    m_listMarker.setFontWeight(QFont::Bold);

    m_orderedMarker = QTextCharFormat();
    setForeground(m_orderedMarker, mixColor(m_accent, m_text, 0.32));
    m_orderedMarker.setFontWeight(QFont::DemiBold);

    m_taskOpen = QTextCharFormat();
    setForeground(m_taskOpen, m_accent);
    m_taskOpen.setBackground(withAlpha(m_accent, m_dark ? 32 : 24));
    m_taskOpen.setFontWeight(QFont::DemiBold);

    m_taskDone = QTextCharFormat();
    setForeground(m_taskDone, m_string);
    m_taskDone.setBackground(withAlpha(m_string, m_dark ? 34 : 26));
    m_taskDone.setFontWeight(QFont::Bold);

    m_taskDoneText = QTextCharFormat();
    setForeground(m_taskDoneText, m_muted);
    m_taskDoneText.setFontStrikeOut(true);

    m_tableHeader = QTextCharFormat();
    m_tableHeader.setBackground(withAlpha(m_codeBackground, m_dark ? 62 : 46));
    setForeground(m_tableHeader, m_accent);
    m_tableHeader.setFontWeight(QFont::DemiBold);

    m_tableRow = QTextCharFormat();
    m_tableRow.setBackground(withAlpha(m_codeBackground, m_dark ? 24 : 18));

    m_tableDelimiter = QTextCharFormat();
    m_tableDelimiter.setBackground(withAlpha(m_codeBackground, m_dark ? 48 : 34));
    setForeground(m_tableDelimiter, m_muted);
    m_tableDelimiter.setFontFixedPitch(true);

    m_tableBorder = QTextCharFormat();
    setForeground(m_tableBorder, withAlpha(m_border, 220));
    m_tableBorder.setFontWeight(QFont::Medium);

    m_linkLabel = QTextCharFormat();
    setForeground(m_linkLabel, m_accent);
    m_linkLabel.setFontWeight(QFont::DemiBold);
    m_linkLabel.setFontUnderline(true);

    m_linkTarget = QTextCharFormat();
    setForeground(m_linkTarget, m_muted);
    m_linkTarget.setFontFixedPitch(true);

    m_imageAlt = QTextCharFormat();
    setForeground(m_imageAlt, m_string);
    m_imageAlt.setFontWeight(QFont::Medium);

    m_inlineCode = QTextCharFormat();
    setForeground(m_inlineCode, m_code);
    m_inlineCode.setBackground(withAlpha(m_codeBackground, m_dark ? 180 : 150));
    m_inlineCode.setFontFixedPitch(true);

    m_boldContent = QTextCharFormat();
    setForeground(m_boldContent, m_text);
    m_boldContent.setFontWeight(QFont::Bold);

    m_boldMarker = QTextCharFormat();
    setForeground(m_boldMarker, m_muted);

    m_italicContent = QTextCharFormat();
    setForeground(m_italicContent, mixColor(m_text, m_accent, 0.08));
    m_italicContent.setFontItalic(true);

    m_italicMarker = QTextCharFormat();
    setForeground(m_italicMarker, m_muted);

    m_strikeContent = QTextCharFormat();
    setForeground(m_strikeContent, m_muted);
    m_strikeContent.setFontStrikeOut(true);

    m_strikeMarker = QTextCharFormat();
    setForeground(m_strikeMarker, withAlpha(m_muted, 170));

    m_markContent = QTextCharFormat();
    setForeground(m_markContent, m_text);
    m_markContent.setBackground(withAlpha(m_string, m_dark ? 52 : 38));

    m_markMarker = QTextCharFormat();
    setForeground(m_markMarker, m_string);

    m_mathContent = QTextCharFormat();
    setForeground(m_mathContent, m_accent);
    m_mathContent.setBackground(withAlpha(m_codeBackground, m_dark ? 100 : 70));
    m_mathContent.setFontFixedPitch(true);
    m_mathContent.setFontWeight(QFont::Medium);

    m_mathMarker = QTextCharFormat();
    setForeground(m_mathMarker, m_muted);

    m_footnote = QTextCharFormat();
    setForeground(m_footnote, m_string);
    m_footnote.setFontWeight(QFont::DemiBold);

    m_htmlTag = QTextCharFormat();
    setForeground(m_htmlTag, m_muted);
    m_htmlTag.setFontFixedPitch(true);

    m_escape = QTextCharFormat();
    setForeground(m_escape, withAlpha(m_muted, 150));

    m_rule = QTextCharFormat();
    setForeground(m_rule, withAlpha(m_border, 220));
    m_rule.setFontWeight(QFont::Bold);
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

void MarkdownHighlighter::applyCaptured(
    const QRegularExpression& expression,
    const QString& text,
    const QTextCharFormat& format,
    int capture)
{
    auto matches = expression.globalMatch(text);
    while (matches.hasNext()) {
        const QRegularExpressionMatch match = matches.next();
        if (match.capturedStart(capture) >= 0) {
            setFormat(
                match.capturedStart(capture),
                match.capturedLength(capture),
                format);
        }
    }
}

void MarkdownHighlighter::applyInlineFormats(const QString& text)
{
    static const QRegularExpression bold(
        QStringLiteral("(\\*\\*|__)(?=\\S)(.+?)(?<=\\S)\\1"));
    auto boldMatches = bold.globalMatch(text);
    while (boldMatches.hasNext()) {
        const auto match = boldMatches.next();
        setFormat(match.capturedStart(2), match.capturedLength(2),
                  m_boldContent);
        setFormat(match.capturedStart(1), match.capturedLength(1),
                  m_boldMarker);
        setFormat(match.capturedEnd(2), match.capturedLength(1),
                  m_boldMarker);
    }

    static const QRegularExpression italicAsterisk(
        QStringLiteral(
            "(?<!\\*)(\\*)(?=\\S)([^*\\n]+?)(?<=\\S)(\\*)(?!\\*)"));
    static const QRegularExpression italicUnderscore(
        QStringLiteral(
            "(?<!_)(_)(?=\\S)([^_\\n]+?)(?<=\\S)(_)(?!_)"));
    for (const QRegularExpression& expression :
         {italicAsterisk, italicUnderscore}) {
        auto matches = expression.globalMatch(text);
        while (matches.hasNext()) {
            const auto match = matches.next();
            setFormat(match.capturedStart(2), match.capturedLength(2),
                      m_italicContent);
            setFormat(match.capturedStart(1), match.capturedLength(1),
                      m_italicMarker);
            setFormat(match.capturedStart(3), match.capturedLength(3),
                      m_italicMarker);
        }
    }

    static const QRegularExpression strike(
        QStringLiteral("(~~)(?=\\S)(.+?)(?<=\\S)(~~)"));
    auto strikeMatches = strike.globalMatch(text);
    while (strikeMatches.hasNext()) {
        const auto match = strikeMatches.next();
        setFormat(match.capturedStart(2), match.capturedLength(2),
                  m_strikeContent);
        setFormat(match.capturedStart(1), match.capturedLength(1),
                  m_strikeMarker);
        setFormat(match.capturedStart(3), match.capturedLength(3),
                  m_strikeMarker);
    }

    static const QRegularExpression mark(
        QStringLiteral("(==)(?=\\S)(.+?)(?<=\\S)(==)"));
    auto markMatches = mark.globalMatch(text);
    while (markMatches.hasNext()) {
        const auto match = markMatches.next();
        setFormat(match.capturedStart(2), match.capturedLength(2),
                  m_markContent);
        setFormat(match.capturedStart(1), match.capturedLength(1),
                  m_markMarker);
        setFormat(match.capturedStart(3), match.capturedLength(3),
                  m_markMarker);
    }

    static const QRegularExpression inlineCode(
        QStringLiteral("`([^`\\n]+)`"));
    applyCaptured(inlineCode, text, m_inlineCode);

    static const QRegularExpression math(
        QStringLiteral("(\\${1,2})(?=\\S)(.+?)(?<=\\S)\\1"));
    auto mathMatches = math.globalMatch(text);
    while (mathMatches.hasNext()) {
        const auto match = mathMatches.next();
        setFormat(match.capturedStart(2), match.capturedLength(2),
                  m_mathContent);
        setFormat(match.capturedStart(1), match.capturedLength(1),
                  m_mathMarker);
        setFormat(match.capturedEnd(2), match.capturedLength(1),
                  m_mathMarker);
    }

    static const QRegularExpression bareUrl(
        QStringLiteral("\\bhttps?://[^\\s<>()]+"));
    applyCaptured(bareUrl, text, m_linkLabel);

    static const QRegularExpression markdownLink(
        QStringLiteral(
            "(\\[)([^\\]\\n]+)(\\]\\()([^\\)\\n]+)(\\))"));
    auto linkMatches = markdownLink.globalMatch(text);
    while (linkMatches.hasNext()) {
        const auto match = linkMatches.next();
        setFormat(match.capturedStart(2), match.capturedLength(2),
                  m_linkLabel);
        setFormat(match.capturedStart(3), match.capturedLength(3),
                  m_escape);
        setFormat(match.capturedStart(4), match.capturedLength(4),
                  m_linkTarget);
        setFormat(match.capturedStart(5), match.capturedLength(5),
                  m_escape);
    }

    static const QRegularExpression wikiLink(
        QStringLiteral("(?<!\\\\)\\[\\[([^\\]\\n]+)\\]\\]"));
    auto wikiMatches = wikiLink.globalMatch(text);
    while (wikiMatches.hasNext()) {
        const auto match = wikiMatches.next();
        setFormat(match.capturedStart(1), match.capturedLength(1),
                  m_linkLabel);
        setFormat(match.capturedStart(), 2, m_escape);
        setFormat(match.capturedEnd() - 2, 2, m_escape);
    }

    static const QRegularExpression image(
        QStringLiteral(
            "(!\\[)([^\\]\\n]*)(\\]\\()([^\\)\\n]+)(\\))"));
    auto imageMatches = image.globalMatch(text);
    while (imageMatches.hasNext()) {
        const auto match = imageMatches.next();
        setFormat(match.capturedStart(1), match.capturedLength(1),
                  m_escape);
        setFormat(match.capturedStart(2), match.capturedLength(2),
                  m_imageAlt);
        setFormat(match.capturedStart(3), match.capturedLength(3),
                  m_escape);
        setFormat(match.capturedStart(4), match.capturedLength(4),
                  m_linkTarget);
        setFormat(match.capturedStart(5), match.capturedLength(5),
                  m_escape);
    }

    static const QRegularExpression footnote(
        QStringLiteral("\\[\\^[^\\]\\n]+\\]"));
    applyCaptured(footnote, text, m_footnote);

    static const QRegularExpression htmlTag(
        QStringLiteral("</?[A-Za-z][^>\\n]*>"));
    applyCaptured(htmlTag, text, m_htmlTag);

    static const QRegularExpression escapedCharacter(
        QStringLiteral("\\\\[\\\\`*{}\\[\\]()#+.!_>~-]"));
    applyCaptured(escapedCharacter, text, m_escape);
}

void MarkdownHighlighter::highlightCodeLine(
    const QString& text, int languageValue)
{
    setFormat(0, text.size(), m_codeBase);
    const CodeLanguage language =
        static_cast<CodeLanguage>(qBound(0, languageValue, 7));
    static const QSet<QString> keywords = {
        QStringLiteral("alignas"), QStringLiteral("alignof"),
        QStringLiteral("auto"), QStringLiteral("bool"),
        QStringLiteral("break"), QStringLiteral("case"),
        QStringLiteral("catch"), QStringLiteral("class"),
        QStringLiteral("const"), QStringLiteral("constexpr"),
        QStringLiteral("continue"), QStringLiteral("default"),
        QStringLiteral("delete"), QStringLiteral("do"),
        QStringLiteral("else"), QStringLiteral("enum"),
        QStringLiteral("explicit"), QStringLiteral("export"),
        QStringLiteral("extern"), QStringLiteral("false"),
        QStringLiteral("for"), QStringLiteral("friend"),
        QStringLiteral("if"), QStringLiteral("import"),
        QStringLiteral("inline"), QStringLiteral("int"),
        QStringLiteral("namespace"), QStringLiteral("new"),
        QStringLiteral("nullptr"), QStringLiteral("override"),
        QStringLiteral("private"), QStringLiteral("property"),
        QStringLiteral("protected"), QStringLiteral("public"),
        QStringLiteral("return"), QStringLiteral("signal"),
        QStringLiteral("slot"), QStringLiteral("static"),
        QStringLiteral("struct"), QStringLiteral("switch"),
        QStringLiteral("template"), QStringLiteral("this"),
        QStringLiteral("throw"), QStringLiteral("true"),
        QStringLiteral("try"), QStringLiteral("typedef"),
        QStringLiteral("typename"), QStringLiteral("using"),
        QStringLiteral("virtual"), QStringLiteral("void"),
        QStringLiteral("while"), QStringLiteral("async"),
        QStringLiteral("await"), QStringLiteral("def"),
        QStringLiteral("elif"), QStringLiteral("except"),
        QStringLiteral("finally"), QStringLiteral("from"),
        QStringLiteral("global"), QStringLiteral("lambda"),
        QStringLiteral("nonlocal"), QStringLiteral("pass"),
        QStringLiteral("raise"), QStringLiteral("yield"),
        QStringLiteral("match"), QStringLiteral("let"),
        QStringLiteral("mut"), QStringLiteral("pub"),
        QStringLiteral("crate"), QStringLiteral("fn"),
        QStringLiteral("impl"), QStringLiteral("trait"),
        QStringLiteral("where"), QStringLiteral("func"),
        QStringLiteral("defer"), QStringLiteral("go"),
        QStringLiteral("chan"), QStringLiteral("select"),
        QStringLiteral("range"), QStringLiteral("var"),
        QStringLiteral("interface"), QStringLiteral("extends"),
        QStringLiteral("implements"), QStringLiteral("instanceof")
    };
    static const QRegularExpression token(
        QStringLiteral(
            "//[^\\n]*|#[^\\n]*|--[^\\n]*|/\\*[\\s\\S]*?\\*/|"
            "<!--[\\s\\S]*?-->|"
            "\"(?:\\\\.|[^\"\\\\])*\"|'(?:\\\\.|[^'\\\\])*'|"
            "`(?:\\\\.|[^`\\\\])*`|"
            "\\b(?:0[xX][0-9A-Fa-f]+|\\d+(?:\\.\\d+)?)\\b|"
            "[A-Za-z_$][A-Za-z0-9_$-]*|<\\/?[A-Za-z][A-Za-z0-9:_-]*"));
    int cursor = 0;
    auto matches = token.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        if (match.capturedStart() > cursor) {
            const int plainLength =
                match.capturedStart() - cursor;
            setFormat(cursor, plainLength, m_codeBase);
        }
        const QString value = match.captured();
        QTextCharFormat format = m_codeBase;
        const bool hashComment =
            value.startsWith(QLatin1Char('#'))
            && (language == CodeLanguage::Python
                || language == CodeLanguage::Shell);
        const bool sqlComment =
            value.startsWith(QStringLiteral("--"))
            && language == CodeLanguage::Sql;
        if (value.startsWith(QStringLiteral("//"))
            || value.startsWith(QStringLiteral("/*"))
            || value.startsWith(QStringLiteral("<!--"))
            || hashComment || sqlComment) {
            format = m_codeComment;
        } else if (value.startsWith(QLatin1Char('"'))
                   || value.startsWith(QLatin1Char('\''))
                   || value.startsWith(QLatin1Char('`'))) {
            format = m_codeString;
        } else if (value.at(0).isDigit()) {
            format = m_codeNumber;
        } else if (value.startsWith(QLatin1Char('<'))
                   || value.startsWith(QStringLiteral("</"))) {
            format = m_codeTag;
        } else if (keywords.contains(value)
                   || (value.startsWith(QLatin1Char('#'))
                       && language == CodeLanguage::Cpp)) {
            format = m_codeKeyword;
        }
        setFormat(match.capturedStart(), match.capturedLength(), format);
        cursor = match.capturedEnd();
    }
    if (cursor < text.size()) {
        setFormat(cursor, text.size() - cursor, m_codeBase);
    }
}

void MarkdownHighlighter::applyTablePipes(const QString& text)
{
    for (int index = 0; index < text.size(); ++index) {
        if (text.at(index) == QLatin1Char('|')
            && (index == 0
                || text.at(index - 1) != QLatin1Char('\\'))) {
            setFormat(index, 1, m_tableBorder);
        }
    }
}

void MarkdownHighlighter::highlightTableLine(
    const QString& text, bool header, bool delimiter)
{
    if (delimiter) {
        setFormat(0, text.size(), m_tableDelimiter);
        applyCaptured(
            QRegularExpression(QStringLiteral(":{1,2}")),
            text, m_linkLabel);
    } else {
        setFormat(0, text.size(),
                  header ? m_tableHeader : m_tableRow);
        applyInlineFormats(text);
    }
    applyTablePipes(text);
}

void MarkdownHighlighter::highlightBlock(const QString& text)
{
    const int previousState = previousBlockState();
    const QString trimmed = text.trimmed();

    if (previousState >= kCodeStateBase) {
        if (isFenceLine(trimmed)) {
            setCurrentBlockState(0);
            setFormat(0, text.size(), m_fenceDelimiter);
            return;
        }
        highlightCodeLine(
            text, previousState - kCodeStateBase);
        setCurrentBlockState(previousState);
        return;
    }

    static const QRegularExpression fence(
        QStringLiteral("^(\\s{0,3})(```+|~~~+)(.*)$"));
    const auto fenceMatch = fence.match(text);
    if (fenceMatch.hasMatch()) {
        const CodeLanguage language =
            languageFromInfo(fenceMatch.captured(3));
        setCurrentBlockState(
            kCodeStateBase + static_cast<int>(language));
        setFormat(0, text.size(), m_fenceDelimiter);
        if (!fenceMatch.captured(3).isEmpty()) {
            setFormat(
                fenceMatch.capturedStart(3),
                fenceMatch.capturedLength(3),
                m_fenceLanguage);
        }
        return;
    }

    setCurrentBlockState(0);
    if (trimmed.isEmpty()) {
        return;
    }

    int setextLevel = 0;
    if (isSetextUnderline(text, &setextLevel)) {
        const QString previousText =
            currentBlock().previous().isValid()
            ? currentBlock().previous().text().trimmed() : QString();
        if (!previousText.isEmpty() && !isFenceLine(previousText)) {
            setFormat(0, text.size(), m_setextUnderline);
            return;
        }
    }

    const QTextBlock next = currentBlock().next();
    int nextSetextLevel = 0;
    if (next.isValid()
        && isSetextUnderline(next.text(), &nextSetextLevel)) {
        const int level = qBound(1, nextSetextLevel, 6) - 1;
        setFormat(0, text.size(), m_headingFormats[level]);
        applyInlineFormats(text);
        return;
    }

    static const QRegularExpression atxHeading(
        QStringLiteral("^(\\s{0,3})(#{1,6})(\\s+)(.*)$"));
    const auto heading = atxHeading.match(text);
    if (heading.hasMatch()) {
        const int level = qBound(
            1, heading.captured(2).size(), 6) - 1;
        setFormat(0, text.size(), m_headingFormats[level]);
        setFormat(
            heading.capturedStart(2),
            heading.capturedLength(2),
            m_headingMarkers[level]);
        applyInlineFormats(text);
        return;
    }

    static const QRegularExpression quote(
        QStringLiteral("^(\\s{0,3}>\\s?)+"));
    const auto quoteMatch = quote.match(text);
    if (quoteMatch.hasMatch()) {
        setFormat(0, text.size(), m_quoteBlock);
        setFormat(
            quoteMatch.capturedStart(),
            quoteMatch.capturedLength(),
            m_quoteMarker);
    }

    if (isHorizontalRule(text)) {
        setFormat(0, text.size(), m_rule);
        return;
    }

    if (isTableDelimiter(text)) {
        highlightTableLine(text, false, true);
        return;
    }

    const bool headerRow =
        next.isValid() && isTableDelimiter(next.text());
    if (text.contains(QLatin1Char('|'))
        && (headerRow || !trimmed.isEmpty())) {
        highlightTableLine(text, headerRow, false);
        return;
    }

    static const QRegularExpression list(
        QStringLiteral("^(\\s*)([-+*]|\\d+[.)])(\\s+)"));
    const auto listMatch = list.match(text);
    if (listMatch.hasMatch()) {
        const bool ordered =
            listMatch.captured(2).at(0).isDigit();
        setFormat(
            listMatch.capturedStart(2),
            listMatch.capturedLength(2),
            ordered ? m_orderedMarker : m_listMarker);

        static const QRegularExpression task(
            QStringLiteral("^\\s*(?:[-+*]|\\d+[.)])\\s+"
                           "(\\[[ xX]\\])(.*)$"));
        const auto taskMatch = task.match(text);
        if (taskMatch.hasMatch()) {
            const bool checked =
                taskMatch.captured(1).compare(
                    QStringLiteral("[ ]")) != 0;
            setFormat(
                taskMatch.capturedStart(1),
                taskMatch.capturedLength(1),
                checked ? m_taskDone : m_taskOpen);
            if (checked) {
                setFormat(
                    taskMatch.capturedStart(2),
                    taskMatch.capturedLength(2),
                    m_taskDoneText);
            }
        }
    }

    applyInlineFormats(text);
}
