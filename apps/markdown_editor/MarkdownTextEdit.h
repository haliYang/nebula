#pragma once

#include <QColor>
#include <QPlainTextEdit>

class MarkdownTextEdit : public QPlainTextEdit
{
public:
    explicit MarkdownTextEdit(QWidget* parent = nullptr);

    int lineNumberAreaWidth() const;
    void paintLineNumberArea(QPaintEvent* event);
    void setThemeColors(const QColor& currentLine,
                        const QColor& lineNumber,
                        const QColor& activeLineNumber);

    int currentLineNumber() const;
    int currentColumnNumber() const;

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    QWidget* m_lineNumberArea = nullptr;
    QColor m_currentLineColor;
    QColor m_lineNumberColor;
    QColor m_activeLineNumberColor;

    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect& rect, int dy);
    void highlightCurrentLine();
};
