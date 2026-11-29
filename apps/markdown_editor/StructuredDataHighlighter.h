#pragma once

#include <QColor>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

class StructuredDataHighlighter final : public QSyntaxHighlighter
{
public:
    enum class Mode {
        Json,
        Xml
    };

    StructuredDataHighlighter(
        Mode mode, QTextDocument* parent = nullptr);

    Mode mode() const;
    void setThemePalette(const QColor& text,
                         const QColor& accent,
                         const QColor& muted,
                         const QColor& code,
                         const QColor& string,
                         const QColor& codeBackground);

protected:
    void highlightBlock(const QString& text) override;

private:
    void rebuildFormats();
    void highlightJson(const QString& text);
    void highlightXml(const QString& text);
    void applyCaptured(
        const QRegularExpression& expression,
        const QString& text,
        const QTextCharFormat& format,
        int capture = 0);

    Mode m_mode;
    QColor m_text;
    QColor m_accent;
    QColor m_muted;
    QColor m_code;
    QColor m_string;
    QColor m_codeBackground;
    QTextCharFormat m_key;
    QTextCharFormat m_stringFormat;
    QTextCharFormat m_number;
    QTextCharFormat m_literal;
    QTextCharFormat m_punctuation;
    QTextCharFormat m_comment;
    QTextCharFormat m_tagName;
    QTextCharFormat m_attribute;
    QTextCharFormat m_entity;
    QTextCharFormat m_doctype;
};
