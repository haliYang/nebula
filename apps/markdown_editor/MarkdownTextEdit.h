#pragma once

#include <QColor>
#include <QFont>
#include <QPlainTextEdit>

class QImage;
class QMimeData;
class QWheelEvent;

class MarkdownTextEdit : public QPlainTextEdit
{
    Q_OBJECT

public:
    explicit MarkdownTextEdit(QWidget* parent = nullptr);

    void setBaseFont(const QFont& font);
    void refreshZoom();
    int zoomPercent() const;

    int lineNumberAreaWidth() const;
    void paintLineNumberArea(QPaintEvent* event);
    void setThemeColors(const QColor& currentLine,
                        const QColor& lineNumber,
                        const QColor& activeLineNumber);

    int currentLineNumber() const;
    int currentColumnNumber() const;

signals:
    void imagePasteRequested(const QImage& image);

protected:
    void insertFromMimeData(const QMimeData* source) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    QWidget* m_lineNumberArea = nullptr;
    QFont m_baseFont;
    int m_zoomPercent = 100;
    int m_zoomWheelRemainder = 0;
    QColor m_currentLineColor;
    QColor m_lineNumberColor;
    QColor m_activeLineNumberColor;

    void updateLineNumberAreaWidth();
    void updateLineNumberArea(const QRect& rect, int dy);
    void highlightCurrentLine();
    void applyZoom();
};
