#include "StructuredDataHighlighter.h"

#include <QFont>

namespace {
constexpr int kXmlCommentState = 1;
constexpr int kXmlCdataState = 2;
}

StructuredDataHighlighter::StructuredDataHighlighter(
    Mode mode, QTextDocument* parent)
    : QSyntaxHighlighter(parent)
    , m_mode(mode)
{
    setThemePalette(
        QColor(QStringLiteral("#dce5f0")),
        QColor(QStringLiteral("#7dd3fc")),
        QColor(QStringLiteral("#8fa1b7")),
        QColor(QStringLiteral("#f9a8d4")),
        QColor(QStringLiteral("#86efac")),
        QColor(QStringLiteral("#111827")));
}

StructuredDataHighlighter::Mode
StructuredDataHighlighter::mode() const
{
    return m_mode;
}

void StructuredDataHighlighter::setThemePalette(
    const QColor& text,
    const QColor& accent,
    const QColor& muted,
    const QColor& code,
    const QColor& string,
    const QColor& codeBackground)
{
    if (m_text == text && m_accent == accent
        && m_muted == muted && m_code == code
        && m_string == string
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

void StructuredDataHighlighter::rebuildFormats()
{
    m_key = QTextCharFormat();
    m_key.setForeground(m_accent);
    m_key.setFontWeight(QFont::DemiBold);
    m_key.setFontFixedPitch(true);

    m_stringFormat = QTextCharFormat();
    m_stringFormat.setForeground(m_string);
    m_stringFormat.setFontFixedPitch(true);

    m_number = QTextCharFormat();
    m_number.setForeground(m_code);
    m_number.setFontFixedPitch(true);

    m_literal = QTextCharFormat();
    m_literal.setForeground(m_code);
    m_literal.setFontWeight(QFont::DemiBold);
    m_literal.setFontFixedPitch(true);

    m_punctuation = QTextCharFormat();
    m_punctuation.setForeground(m_muted);
    m_punctuation.setFontFixedPitch(true);

    m_comment = QTextCharFormat();
    m_comment.setForeground(m_muted);
    m_comment.setFontItalic(true);
    m_comment.setFontFixedPitch(true);

    m_tagName = QTextCharFormat();
    m_tagName.setForeground(m_accent);
    m_tagName.setFontWeight(QFont::DemiBold);
    m_tagName.setFontFixedPitch(true);

    m_attribute = QTextCharFormat();
    m_attribute.setForeground(m_text);
    m_attribute.setFontWeight(QFont::Medium);
    m_attribute.setFontFixedPitch(true);

    m_entity = QTextCharFormat();
    m_entity.setForeground(m_string);
    m_entity.setFontWeight(QFont::Medium);
    m_entity.setFontFixedPitch(true);

    m_doctype = QTextCharFormat();
    m_doctype.setForeground(m_code);
    m_doctype.setFontWeight(QFont::DemiBold);
    m_doctype.setFontFixedPitch(true);
}

void StructuredDataHighlighter::applyCaptured(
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

void StructuredDataHighlighter::highlightJson(
    const QString& text)
{
    static const QRegularExpression comments(
        QStringLiteral("//[^\\n]*|/\\*[\\s\\S]*?\\*/"));
    static const QRegularExpression strings(
        QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\""));
    static const QRegularExpression keys(
        QStringLiteral("\"(?:\\\\.|[^\"\\\\])*\"(?=\\s*:)"));
    static const QRegularExpression numbers(
        QStringLiteral("-?\\b\\d+(?:\\.\\d+)?(?:[eE][+-]?\\d+)?\\b"));
    static const QRegularExpression literals(
        QStringLiteral("\\b(?:true|false|null)\\b"));
    static const QRegularExpression punctuation(
        QStringLiteral("[{}\\[\\],:]"));

    applyCaptured(comments, text, m_comment);
    applyCaptured(strings, text, m_stringFormat);
    applyCaptured(keys, text, m_key);
    applyCaptured(numbers, text, m_number);
    applyCaptured(literals, text, m_literal);
    applyCaptured(punctuation, text, m_punctuation);
}

void StructuredDataHighlighter::highlightXml(
    const QString& text)
{
    const int previousState = previousBlockState();
    if (previousState == kXmlCommentState) {
        const int end = text.indexOf(QStringLiteral("-->"));
        if (end < 0) {
            setFormat(0, text.size(), m_comment);
            setCurrentBlockState(kXmlCommentState);
            return;
        }
        setFormat(0, end + 3, m_comment);
        setCurrentBlockState(0);
        return;
    }
    if (previousState == kXmlCdataState) {
        const int end = text.indexOf(QStringLiteral("]]>"));
        if (end < 0) {
            setFormat(0, text.size(), m_stringFormat);
            setCurrentBlockState(kXmlCdataState);
            return;
        }
        setFormat(0, end + 3, m_stringFormat);
        setCurrentBlockState(0);
        return;
    }

    setCurrentBlockState(0);
    const int commentStart = text.indexOf(QStringLiteral("<!--"));
    if (commentStart >= 0
        && text.indexOf(QStringLiteral("-->"), commentStart + 4) < 0) {
        setFormat(
            commentStart, text.size() - commentStart, m_comment);
        setCurrentBlockState(kXmlCommentState);
        return;
    }
    const int cdataStart = text.indexOf(QStringLiteral("<![CDATA["));
    if (cdataStart >= 0
        && text.indexOf(QStringLiteral("]]>"), cdataStart + 9) < 0) {
        setFormat(
            cdataStart, text.size() - cdataStart, m_stringFormat);
        setCurrentBlockState(kXmlCdataState);
        return;
    }

    static const QRegularExpression comments(
        QStringLiteral("<!--[\\s\\S]*?-->"));
    static const QRegularExpression cdata(
        QStringLiteral("<!\\[CDATA\\[[\\s\\S]*?\\]\\]>"));
    static const QRegularExpression doctype(
        QStringLiteral("<!DOCTYPE\\b[^>]*>"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression processingInstruction(
        QStringLiteral("<\\?[\\s\\S]*?\\?>"));
    static const QRegularExpression tag(
        QStringLiteral("</?\\s*([A-Za-z_][A-Za-z0-9:._-]*)"));
    static const QRegularExpression attribute(
        QStringLiteral("\\b([A-Za-z_:][A-Za-z0-9:._-]*)(?=\\s*=)"));
    static const QRegularExpression strings(
        QStringLiteral("\"(?:[^\"]|\"\")*\"|'(?:[^']|'')*'"));
    static const QRegularExpression entities(
        QStringLiteral("&(?:#\\d+|#x[0-9A-Fa-f]+|[A-Za-z][A-Za-z0-9]+);"));

    applyCaptured(comments, text, m_comment);
    applyCaptured(cdata, text, m_stringFormat);
    applyCaptured(doctype, text, m_doctype);
    applyCaptured(processingInstruction, text, m_doctype);
    auto tags = tag.globalMatch(text);
    while (tags.hasNext()) {
        const QRegularExpressionMatch match = tags.next();
        setFormat(
            match.capturedStart(),
            match.capturedStart(1) - match.capturedStart(),
            m_punctuation);
        setFormat(
            match.capturedStart(1),
            match.capturedLength(1),
            m_tagName);
    }
    applyCaptured(attribute, text, m_attribute, 1);
    applyCaptured(strings, text, m_stringFormat);
    applyCaptured(entities, text, m_entity);
    applyCaptured(
        QRegularExpression(QStringLiteral("[<>/=]")),
        text, m_punctuation);
}

void StructuredDataHighlighter::highlightBlock(
    const QString& text)
{
    if (m_mode == Mode::Json) {
        setCurrentBlockState(0);
        highlightJson(text);
    } else {
        highlightXml(text);
    }
}
