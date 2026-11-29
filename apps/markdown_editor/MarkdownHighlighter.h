#pragma once

#include <QColor>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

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
    void rebuildFormats();
    void applyInlineFormats(const QString& text);
    void highlightCodeLine(const QString& text, int language);
    void highlightTableLine(
        const QString& text, bool header, bool delimiter);
    void applyCaptured(
        const QRegularExpression& expression,
        const QString& text,
        const QTextCharFormat& format,
        int capture = 0);
    void applyTablePipes(const QString& text);

    bool m_dark = true;
    QColor m_text;
    QColor m_accent;
    QColor m_muted;
    QColor m_code;
    QColor m_string;
    QColor m_codeBackground;
    QColor m_border;

    QTextCharFormat m_headingFormats[6];
    QTextCharFormat m_headingMarkers[6];
    QTextCharFormat m_setextUnderline;
    QTextCharFormat m_fenceDelimiter;
    QTextCharFormat m_fenceLanguage;
    QTextCharFormat m_codeBase;
    QTextCharFormat m_codeKeyword;
    QTextCharFormat m_codeString;
    QTextCharFormat m_codeNumber;
    QTextCharFormat m_codeComment;
    QTextCharFormat m_codeTag;
    QTextCharFormat m_quoteBlock;
    QTextCharFormat m_quoteMarker;
    QTextCharFormat m_listMarker;
    QTextCharFormat m_orderedMarker;
    QTextCharFormat m_taskOpen;
    QTextCharFormat m_taskDone;
    QTextCharFormat m_taskDoneText;
    QTextCharFormat m_tableHeader;
    QTextCharFormat m_tableRow;
    QTextCharFormat m_tableDelimiter;
    QTextCharFormat m_tableBorder;
    QTextCharFormat m_linkLabel;
    QTextCharFormat m_linkTarget;
    QTextCharFormat m_imageAlt;
    QTextCharFormat m_inlineCode;
    QTextCharFormat m_boldContent;
    QTextCharFormat m_boldMarker;
    QTextCharFormat m_italicContent;
    QTextCharFormat m_italicMarker;
    QTextCharFormat m_strikeContent;
    QTextCharFormat m_strikeMarker;
    QTextCharFormat m_markContent;
    QTextCharFormat m_markMarker;
    QTextCharFormat m_mathContent;
    QTextCharFormat m_mathMarker;
    QTextCharFormat m_footnote;
    QTextCharFormat m_htmlTag;
    QTextCharFormat m_escape;
    QTextCharFormat m_rule;
};
