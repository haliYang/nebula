#pragma once

#include <QColor>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

class HtmlHighlighter final : public QSyntaxHighlighter
{
public:
    explicit HtmlHighlighter(QTextDocument* parent = nullptr);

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
    void highlightCss(const QString& text);
    void highlightScript(const QString& text);
    void applyCaptured(
        const QRegularExpression& expression,
        const QString& text,
        const QTextCharFormat& format,
        int capture = 0);

    QColor m_text;
    QColor m_accent;
    QColor m_muted;
    QColor m_code;
    QColor m_string;
    QColor m_codeBackground;
    QTextCharFormat m_tagName;
    QTextCharFormat m_attribute;
    QTextCharFormat m_stringFormat;
    QTextCharFormat m_comment;
    QTextCharFormat m_doctype;
    QTextCharFormat m_entity;
    QTextCharFormat m_punctuation;
    QTextCharFormat m_cssProperty;
    QTextCharFormat m_scriptKeyword;
    QTextCharFormat m_number;
};
