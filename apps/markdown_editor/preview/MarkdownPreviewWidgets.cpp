#include "MarkdownPreviewWidgets.h"

#include <QImage>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTextDocument>
#include <QUrl>

MarkdownPreviewBrowser::MarkdownPreviewBrowser(QWidget* parent)
    : QTextBrowser(parent)
{
    updateContentMargins();
}
void MarkdownPreviewBrowser::setContentLayout(
    int maximumWidth,
    int horizontalPadding,
    int topPadding)
{
    m_maximumContentWidth = qMax(320, maximumWidth);
    m_horizontalPadding = qMax(0, horizontalPadding);
    m_topPadding = qMax(0, topPadding);
    updateContentMargins();
}

void MarkdownPreviewBrowser::resizeEvent(QResizeEvent* event)
{
    QTextBrowser::resizeEvent(event);
    updateContentMargins();
}

void MarkdownPreviewBrowser::updateContentMargins()
{
    const int scrollbarWidth =
        verticalScrollBar()->isVisible()
            ? verticalScrollBar()->width() : 0;
    const int availableWidth = qMax(
        0, width() - scrollbarWidth - 2 * frameWidth());
    const int adaptivePadding = availableWidth < 720 ? 24 : 48;
    const int horizontal = qMax(
        adaptivePadding,
        (availableWidth - m_maximumContentWidth) / 2);
    const QMargins margins(
        horizontal, m_topPadding, horizontal, 0);
    if (viewportMargins() == margins) {
        return;
    }
    setViewportMargins(
        margins.left(), margins.top(),
        margins.right(), margins.bottom());
}

QVariant MarkdownPreviewBrowser::loadResource(
    int type, const QUrl& name)
{
    if (type == QTextDocument::ImageResource && name.isLocalFile()) {
        QImage image(name.toLocalFile());
        if (!image.isNull()) {
            const int availableWidth =
                qMax(120, viewport()->width() - 72);
            if (image.width() > availableWidth) {
                image = image.scaledToWidth(
                    availableWidth, Qt::SmoothTransformation);
            }
            return image;
        }
    }
    return QTextBrowser::loadResource(type, name);
}
