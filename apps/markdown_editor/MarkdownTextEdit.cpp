#include "MarkdownTextEdit.h"

#include <QImage>
#include <QMimeData>
#include <QPainter>
#include <QResizeEvent>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextEdit>
#include <QWheelEvent>

namespace {
constexpr int kZoomWheelStep = 120;
constexpr int kZoomPercentStep = 10;
constexpr int kMinimumZoomPercent = 50;
constexpr int kMaximumZoomPercent = 300;
constexpr qreal kMinimumPointSize = 6.0;
constexpr qreal kMaximumPointSize = 48.0;

class LineNumberArea final : public QWidget
{
public:
    explicit LineNumberArea(MarkdownTextEdit* editor)
        : QWidget(editor)
        , m_editor(editor)
    {
        setCursor(Qt::ArrowCursor);
    }

protected:
    void paintEvent(QPaintEvent* event) override
    {
        m_editor->paintLineNumberArea(event);
    }

private:
    MarkdownTextEdit* m_editor;
};
}

MarkdownTextEdit::MarkdownTextEdit(QWidget* parent)
    : QPlainTextEdit(parent)
    , m_lineNumberArea(new LineNumberArea(this))
{
    setFrameShape(QFrame::NoFrame);
    setLineWrapMode(QPlainTextEdit::WidgetWidth);
    m_baseFont = font();
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 4);

    connect(this, &QPlainTextEdit::blockCountChanged,
            this, [this] { updateLineNumberAreaWidth(); });
    connect(this, &QPlainTextEdit::updateRequest,
            this, [this](const QRect& rect, int dy) {
                updateLineNumberArea(rect, dy);
            });
    connect(this, &QPlainTextEdit::cursorPositionChanged,
            this, [this] {
                highlightCurrentLine();
                updateLineNumberArea(viewport()->rect(), 0);
            });

    updateLineNumberAreaWidth();
    highlightCurrentLine();
}

void MarkdownTextEdit::setBaseFont(const QFont& font)
{
    m_baseFont = font;
    applyZoom();
}

void MarkdownTextEdit::refreshZoom()
{
    applyZoom();
}

int MarkdownTextEdit::zoomPercent() const
{
    return m_zoomPercent;
}

void MarkdownTextEdit::insertFromMimeData(
    const QMimeData* source)
{
    if (source && source->hasImage() && !source->hasText()) {
        const QImage image =
            qvariant_cast<QImage>(source->imageData());
        if (!image.isNull()) {
            emit imagePasteRequested(image);
            return;
        }
    }
    QPlainTextEdit::insertFromMimeData(source);
}

int MarkdownTextEdit::lineNumberAreaWidth() const
{
    int digits = 1;
    int maxNumber = qMax(1, blockCount());
    while (maxNumber >= 10) {
        maxNumber /= 10;
        ++digits;
    }
    return 18 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
}

void MarkdownTextEdit::paintLineNumberArea(QPaintEvent* event)
{
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), Qt::transparent);

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block)
                         .translated(contentOffset())
                         .top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    const int currentBlock = textCursor().blockNumber();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            const QString number = QString::number(blockNumber + 1);
            painter.setPen(blockNumber == currentBlock
                               ? m_activeLineNumberColor
                               : m_lineNumberColor);
            painter.drawText(
                0,
                top,
                m_lineNumberArea->width() - 8,
                fontMetrics().height(),
                Qt::AlignRight | Qt::AlignVCenter,
                number);
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void MarkdownTextEdit::setThemeColors(const QColor& currentLine,
                                      const QColor& lineNumber,
                                      const QColor& activeLineNumber)
{
    m_currentLineColor = currentLine;
    m_lineNumberColor = lineNumber;
    m_activeLineNumberColor = activeLineNumber;
    highlightCurrentLine();
    updateLineNumberArea(viewport()->rect(), 0);
}

int MarkdownTextEdit::currentLineNumber() const
{
    return textCursor().blockNumber() + 1;
}

int MarkdownTextEdit::currentColumnNumber() const
{
    return textCursor().positionInBlock() + 1;
}

void MarkdownTextEdit::resizeEvent(QResizeEvent* event)
{
    QPlainTextEdit::resizeEvent(event);
    const QRect rect = contentsRect();
    m_lineNumberArea->setGeometry(
        QRect(rect.left(), rect.top(), lineNumberAreaWidth(), rect.height()));
}

void MarkdownTextEdit::wheelEvent(QWheelEvent* event)
{
    if (!event->modifiers().testFlag(Qt::ControlModifier)) {
        m_zoomWheelRemainder = 0;
        QPlainTextEdit::wheelEvent(event);
        return;
    }

    int delta = event->angleDelta().y();
    if (delta == 0) {
        delta = event->pixelDelta().y();
    }
    if (delta == 0) {
        QPlainTextEdit::wheelEvent(event);
        return;
    }

    m_zoomWheelRemainder += delta;
    const int steps = qBound(
        -5, m_zoomWheelRemainder / kZoomWheelStep, 5);
    if (steps == 0) {
        event->accept();
        return;
    }
    m_zoomWheelRemainder -= steps * kZoomWheelStep;
    const int nextZoom = qBound(
        kMinimumZoomPercent,
        m_zoomPercent + steps * kZoomPercentStep,
        kMaximumZoomPercent);
    if (nextZoom != m_zoomPercent) {
        m_zoomPercent = nextZoom;
        applyZoom();
    }
    event->accept();
}

void MarkdownTextEdit::updateLineNumberAreaWidth()
{
    const int width = lineNumberAreaWidth();
    setViewportMargins(width, 0, 0, 0);
    if (m_lineNumberArea) {
        const QRect rect = contentsRect();
        m_lineNumberArea->setGeometry(
            QRect(rect.left(), rect.top(), width, rect.height()));
    }
}

void MarkdownTextEdit::updateLineNumberArea(const QRect& rect, int dy)
{
    if (dy != 0) {
        m_lineNumberArea->scroll(0, dy);
    } else {
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(),
                                 rect.height());
    }

    if (rect.contains(viewport()->rect())) {
        updateLineNumberAreaWidth();
    }
}

void MarkdownTextEdit::highlightCurrentLine()
{
    QList<QTextEdit::ExtraSelection> selections;
    if (!isReadOnly() && m_currentLineColor.isValid()) {
        QTextEdit::ExtraSelection selection;
        selection.format.setBackground(m_currentLineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        selections.append(selection);
    }
    setExtraSelections(selections);
}

void MarkdownTextEdit::applyZoom()
{
    QFont zoomFont = m_baseFont;
    const qreal scale = m_zoomPercent / 100.0;
    if (m_baseFont.pointSizeF() > 0.0) {
        zoomFont.setPointSizeF(qBound(
            kMinimumPointSize,
            m_baseFont.pointSizeF() * scale,
            kMaximumPointSize));
    } else if (m_baseFont.pixelSize() > 0) {
        zoomFont.setPixelSize(qRound(
            m_baseFont.pixelSize() * scale));
    }
    setFont(zoomFont);
    if (document()) {
        document()->setDefaultFont(zoomFont);
    }
    setTabStopDistance(
        fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 4);
    updateLineNumberAreaWidth();
    viewport()->update();
}
