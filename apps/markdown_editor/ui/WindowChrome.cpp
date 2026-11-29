#include "WindowChrome.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QMouseEvent>
#include <QPainter>
#include <QWindow>

void MarkdownWindowTitleBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !childAt(event->pos())) {
        if (QWindow* window = this->window()->windowHandle()) {
            window->startSystemMove();
            event->accept();
            return;
        }
    }
    QToolBar::mousePressEvent(event);
}

void MarkdownWindowTitleBar::mouseDoubleClickEvent(
    QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !childAt(event->pos())) {
        QWidget* topLevel = window();
        if (topLevel->isMaximized()) {
            topLevel->showNormal();
        } else {
            topLevel->showMaximized();
        }
        event->accept();
        return;
    }
    QToolBar::mouseDoubleClickEvent(event);
}

MarkdownWindowBorderOverlay::MarkdownWindowBorderOverlay(
    QWidget* parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
}

void MarkdownWindowBorderOverlay::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(
        DesignThemeManager::instance()->color(
            QStringLiteral("appBorderStrong"),
            QColor(QStringLiteral("#D5D5D0"))),
        1.0));
    painter.drawRoundedRect(
        QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5),
        12, 12);
}
