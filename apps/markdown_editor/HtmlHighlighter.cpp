#include "HtmlHighlighter.h"

#include <QFont>
#include <QSet>

namespace {
constexpr int kCommentState = 1;
constexpr int kStyleState = 2;
constexpr int kScriptState = 3;
}

HtmlHighlighter::HtmlHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent)
{
    setThemePalette(
        QColor(QStringLiteral("#dce5f0")),
        QColor(QStringLiteral("#7dd3fc")),
        QColor(QStringLiteral("#8fa1b7")),
        QColor(QStringLiteral("#f9a8d4")),
        QColor(QStringLiteral("#86efac")),
        QColor(QStringLiteral("#111827")));
}

void HtmlHighlighter::setThemePalette(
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

void HtmlHighlighter::rebuildFormats()
{
    m_tagName = QTextCharFormat();
    m_tagName.setForeground(m_accent);
    m_tagName.setFontWeight(QFont::DemiBold);
    m_tagName.setFontFixedPitch(true);

    m_attribute = QTextCharFormat();
    m_attribute.setForeground(m_muted);
    m_attribute.setFontFixedPitch(true);

    m_stringFormat = QTextCharFormat();
    m_stringFormat.setForeground(m_string);
    m_stringFormat.setFontFixedPitch(true);

    m_comment = QTextCharFormat();
    m_comment.setForeground(m_muted);
    m_comment.setFontItalic(true);
    m_comment.setFontFixedPitch(true);

    m_doctype = QTextCharFormat();
    m_doctype.setForeground(m_code);
    m_doctype.setFontWeight(QFont::DemiBold);
    m_doctype.setFontFixedPitch(true);

    m_entity = QTextCharFormat();
    m_entity.setForeground(m_string);
    m_entity.setFontWeight(QFont::Medium);
    m_entity.setFontFixedPitch(true);

    m_punctuation = QTextCharFormat();
    m_punctuation.setForeground(m_muted);
    m_punctuation.setFontFixedPitch(true);

    m_cssProperty = QTextCharFormat();
    m_cssProperty.setForeground(m_accent);
    m_cssProperty.setFontWeight(QFont::DemiBold);
    m_cssProperty.setFontFixedPitch(true);

    m_scriptKeyword = QTextCharFormat();
    m_scriptKeyword.setForeground(m_accent);
    m_scriptKeyword.setFontWeight(QFont::DemiBold);
    m_scriptKeyword.setFontFixedPitch(true);

    m_number = QTextCharFormat();
    m_number.setForeground(m_code);
    m_number.setFontFixedPitch(true);
}

void HtmlHighlighter::applyCaptured(
    const QRegularExpression& expression,
    const QString& text,
    const QTextCharFormat& format,
    int capture)
{
    auto matches = expression.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        if (match.capturedStart(capture) >= 0) {
            setFormat(
                match.capturedStart(capture),
                match.capturedLength(capture),
                format);
        }
    }
}

void HtmlHighlighter::highlightCss(const QString& text)
{
    static const QRegularExpression property(
        QStringLiteral("^\\s*([A-Za-z_-][A-Za-z0-9_-]*)(?=\\s*:)"));
    static const QRegularExpression strings(
        QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"|'(?:\\\\.|[^'\\\\])*'"));
    static const QRegularExpression numbers(
        QStringLiteral("\\b\\d+(?:\\.\\d+)?(?:px|pt|em|rem|%|s|ms)?\\b"));
    applyCaptured(property, text, m_cssProperty, 1);
    applyCaptured(strings, text, m_stringFormat);
    applyCaptured(numbers, text, m_number);
    applyCaptured(
        QRegularExpression(QStringLiteral("[{};:]")),
        text, m_punctuation);
}

void HtmlHighlighter::highlightScript(const QString& text)
{
    static const QRegularExpression strings(
        QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"|'(?:\\\\.|[^'\\\\])*'"));
    static const QRegularExpression numbers(
        QStringLiteral("\\b\\d+(?:\\.\\d+)?\\b"));
    static const QRegularExpression comments(
        QStringLiteral("//[^\\n]*|/\\*[\\s\\S]*?\\*/"));
    static const QRegularExpression words(
        QStringLiteral("\\b[A-Za-z_$][A-Za-z0-9_$]*\\b"));
    static const QSet<QString> keywords = {
        QStringLiteral("async"), QStringLiteral("await"),
        QStringLiteral("break"), QStringLiteral("case"),
        QStringLiteral("catch"), QStringLiteral("class"),
        QStringLiteral("const"), QStringLiteral("continue"),
        QStringLiteral("default"), QStringLiteral("delete"),
        QStringLiteral("do"), QStringLiteral("else"),
        QStringLiteral("export"), QStringLiteral("extends"),
        QStringLiteral("false"), QStringLiteral("finally"),
        QStringLiteral("for"), QStringLiteral("from"),
        QStringLiteral("function"), QStringLiteral("if"),
        QStringLiteral("import"), QStringLiteral("in"),
        QStringLiteral("instanceof"), QStringLiteral("let"),
        QStringLiteral("new"), QStringLiteral("null"),
        QStringLiteral("of"), QStringLiteral("return"),
        QStringLiteral("static"), QStringLiteral("super"),
        QStringLiteral("switch"), QStringLiteral("this"),
        QStringLiteral("throw"), QStringLiteral("true"),
        QStringLiteral("try"), QStringLiteral("typeof"),
        QStringLiteral("var"), QStringLiteral("while"),
        QStringLiteral("yield")
    };
    applyCaptured(strings, text, m_stringFormat);
    applyCaptured(comments, text, m_comment);
    applyCaptured(numbers, text, m_number);
    auto matches = words.globalMatch(text);
    while (matches.hasNext()) {
        const auto match = matches.next();
        if (keywords.contains(match.captured())) {
            setFormat(
                match.capturedStart(),
                match.capturedLength(),
                m_scriptKeyword);
        }
    }
}

void HtmlHighlighter::highlightBlock(const QString& text)
{
    const int previousState = previousBlockState();
    if (previousState == kCommentState) {
        const int end = text.indexOf(QStringLiteral("-->"));
        if (end < 0) {
            setFormat(0, text.size(), m_comment);
            setCurrentBlockState(kCommentState);
            return;
        }
        setFormat(0, end + 3, m_comment);
        setCurrentBlockState(0);
        return;
    }
    if (previousState == kStyleState) {
        highlightCss(text);
        if (!text.contains(QStringLiteral("</style>"),
                           Qt::CaseInsensitive)) {
            setCurrentBlockState(kStyleState);
        } else {
            setCurrentBlockState(0);
        }
        return;
    }
    if (previousState == kScriptState) {
        highlightScript(text);
        if (!text.contains(QStringLiteral("</script>"),
                           Qt::CaseInsensitive)) {
            setCurrentBlockState(kScriptState);
        } else {
            setCurrentBlockState(0);
        }
        return;
    }

    setCurrentBlockState(0);
    static const QRegularExpression commentStart(
        QStringLiteral("<!--"));
    const auto comment = commentStart.match(text);
    if (comment.hasMatch()
        && text.indexOf(QStringLiteral("-->"), comment.capturedEnd()) < 0) {
        setFormat(comment.capturedStart(),
                  text.size() - comment.capturedStart(),
                  m_comment);
        setCurrentBlockState(kCommentState);
        return;
    }

    static const QRegularExpression doctype(
        QStringLiteral("<!doctype\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    applyCaptured(doctype, text, m_doctype);

    static const QRegularExpression comments(
        QStringLiteral("<!--[\\s\\S]*?-->"));
    applyCaptured(comments, text, m_comment);

    static const QRegularExpression tag(
        QStringLiteral("</?\\s*([A-Za-z][A-Za-z0-9:_-]*)"));
    auto tags = tag.globalMatch(text);
    while (tags.hasNext()) {
        const auto match = tags.next();
        setFormat(
            match.capturedStart(),
            match.capturedStart(1) - match.capturedStart(),
            m_punctuation);
        setFormat(
            match.capturedStart(1),
            match.capturedLength(1),
            m_tagName);
    }

    static const QRegularExpression attribute(
        QStringLiteral("\\b([A-Za-z_:][A-Za-z0-9:._-]*)(?=\\s*=)"));
    applyCaptured(attribute, text, m_attribute, 1);

    static const QRegularExpression strings(
        QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"|'(?:\\\\.|[^'\\\\])*'"));
    applyCaptured(strings, text, m_stringFormat);

    static const QRegularExpression entities(
        QStringLiteral("&(?:#\\d+|#x[0-9A-Fa-f]+|[A-Za-z][A-Za-z0-9]+);"));
    applyCaptured(entities, text, m_entity);

    if (text.contains(QStringLiteral("<style"),
                      Qt::CaseInsensitive)
        && !text.contains(QStringLiteral("</style>"),
                          Qt::CaseInsensitive)) {
        setCurrentBlockState(kStyleState);
    } else if (text.contains(QStringLiteral("<script"),
                             Qt::CaseInsensitive)
               && !text.contains(QStringLiteral("</script>"),
                                 Qt::CaseInsensitive)) {
        setCurrentBlockState(kScriptState);
    }
}
