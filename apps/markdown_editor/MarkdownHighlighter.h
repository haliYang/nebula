#pragma once

#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVector>

class MarkdownHighlighter final : public QSyntaxHighlighter
{
public:
    explicit MarkdownHighlighter(QTextDocument* parent = nullptr);

    void setDarkTheme(bool dark);
    void setThemePalette(const QColor& text,
                         const QColor& accent,
                         const QColor& muted,
                         const QColor& code,
                         const QColor& string,
                         const QColor& codeBackground);

protected:
    void highlightBlock(const QString& text) override;

private:
    struct Rule {
        QRegularExpression expression;
        QTextCharFormat format;
    };

    void rebuildFormats();
    void applyRule(const Rule& rule, const QString& text);

    bool m_dark = true;
    QColor m_text;
    QColor m_accent;
    QColor m_muted;
    QColor m_code;
    QColor m_string;
    QColor m_codeBackground;
    QVector<Rule> m_rules;
    QTextCharFormat m_headingFormat;
    QTextCharFormat m_fenceFormat;
    QTextCharFormat m_quoteFormat;
    QTextCharFormat m_listMarkerFormat;
};
