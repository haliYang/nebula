#include "ClosableListWidget.h"

#include <QContextMenuEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>

class ClosableListDelegate final : public QStyledItemDelegate
{
public:
    explicit ClosableListDelegate(ClosableListWidget* list)
        : m_list(list)
    {
    }

    void paint(QPainter* painter,
               const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;

private:
    ClosableListWidget* m_list;
};

ClosableListWidget::ClosableListWidget(QWidget* parent)
    : QListWidget(parent)
    , m_delegate(new ClosableListDelegate(this))
{
    setMouseTracking(true);
    setItemDelegate(m_delegate);
}

void ClosableListWidget::contextMenuEvent(QContextMenuEvent* event)
{
    const QPoint position =
        viewport()->mapFromGlobal(event->globalPos());
    const int row = indexAt(position).row();
    if (row < 0 || !m_contextMenuHandler) {
        QListWidget::contextMenuEvent(event);
        return;
    }
    m_contextMenuHandler(row, event->globalPos());
    event->accept();
}

QRect ClosableListWidget::closeButtonRect(
    const QRect& itemRect) const
{
    const int size = 16;
    return QRect(itemRect.right() - size - 7,
                 itemRect.center().y() - size / 2,
                 size, size);
}

void ClosableListWidget::mouseMoveEvent(QMouseEvent* event)
{
    const QModelIndex index = indexAt(event->pos());
    const int row = index.row();
    const bool overClose =
        index.isValid()
        && closeButtonRect(visualRect(index)).contains(event->pos());
    if (row != m_hoveredRow || overClose != m_hoveredCloseButton) {
        m_hoveredRow = row;
        m_hoveredCloseButton = overClose;
        viewport()->update();
    }
    QListWidget::mouseMoveEvent(event);
}

void ClosableListWidget::leaveEvent(QEvent* event)
{
    if (m_hoveredRow >= 0 || m_hoveredCloseButton) {
        m_hoveredRow = -1;
        m_hoveredCloseButton = false;
        viewport()->update();
    }
    QListWidget::leaveEvent(event);
}

void ClosableListWidget::mouseReleaseEvent(QMouseEvent* event)
{
    const QModelIndex index = indexAt(event->pos());
    if (event->button() == Qt::LeftButton && index.isValid()
        && closeButtonRect(visualRect(index)).contains(event->pos())
        && m_closeHandler) {
        m_closeHandler(index.row());
        event->accept();
        return;
    }
    QListWidget::mouseReleaseEvent(event);
}

void ClosableListWidget::mousePressEvent(QMouseEvent* event)
{
    const QModelIndex index = indexAt(event->pos());
    if (event->button() == Qt::LeftButton && index.isValid()
        && closeButtonRect(visualRect(index)).contains(event->pos())) {
        event->accept();
        return;
    }
    if (event->button() == Qt::RightButton) {
        event->accept();
        return;
    }
    QListWidget::mousePressEvent(event);
}

void ClosableListDelegate::paint(
    QPainter* painter,
    const QStyleOptionViewItem& option,
    const QModelIndex& index) const
{
    QStyledItemDelegate::paint(painter, option, index);
    if (!m_list
        || (!m_list->alwaysShowClose()
            && index.row() != m_list->hoveredRow())) {
        return;
    }
    const QRect button = m_list->closeButtonRect(option.rect);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    if (m_list->hoveredCloseButton()) {
        QColor background =
            option.palette.color(QPalette::Highlight);
        background.setAlpha(165);
        painter->setPen(Qt::NoPen);
        painter->setBrush(background);
        painter->drawRoundedRect(button, 3, 3);
    }
    if (!m_list->closeIcon().isNull()) {
        m_list->closeIcon().paint(
            painter, button, Qt::AlignCenter, QIcon::Normal);
    } else {
        QPen pen(option.palette.color(QPalette::ButtonText), 1.2);
        pen.setCapStyle(Qt::RoundCap);
        painter->setPen(pen);
        const int inset = 5;
        painter->drawLine(button.topLeft() + QPoint(inset, inset),
                          button.bottomRight() - QPoint(inset, inset));
        painter->drawLine(button.topRight() + QPoint(-inset, inset),
                          button.bottomLeft() + QPoint(inset, -inset));
    }
    painter->restore();
}
