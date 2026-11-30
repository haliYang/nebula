#include "WindowChrome.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QApplication>
#include <QDateTime>
#include <QMouseEvent>
#include <QPainter>
#include <QTabBar>
#include <QToolButton>

namespace {
QPoint globalMousePosition(const QMouseEvent* event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    return event->globalPosition().toPoint();
#else
    return event->globalPos();
#endif
}

bool crossedDragThreshold(
    const QPoint& start, const QPoint& current)
{
    return (current - start).manhattanLength()
        >= QApplication::startDragDistance();
}

bool isWithinDoubleClickInterval(qint64 elapsedMs)
{
    return elapsedMs >= 0
        && elapsedMs <= QApplication::doubleClickInterval();
}
} // namespace

bool MarkdownWindowTitleBar::beginWindowPress(
    QMouseEvent* event)
{
    const QPoint position = globalMousePosition(event);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool doubleClick =
        m_lastWindowClickTimeMs > 0
        && isWithinDoubleClickInterval(
            now - m_lastWindowClickTimeMs)
        && (position - m_lastWindowClickPosition)
               .manhattanLength()
            <= QApplication::startDragDistance();
    if (doubleClick) {
        m_lastWindowClickTimeMs = 0;
        m_windowDragPending = false;
        toggleWindowMaximized();
        return true;
    }

    m_lastWindowClickTimeMs = now;
    m_lastWindowClickPosition = position;
    m_pendingWindowDragPosition = position;
    m_windowDragPending = true;
    return false;
}

void MarkdownWindowTitleBar::toggleWindowMaximized()
{
    QWidget* topLevel = window();
    if (topLevel->isMaximized()) {
        topLevel->showNormal();
    } else {
        topLevel->showMaximized();
    }
}

void MarkdownWindowTitleBar::beginWindowDrag(
    const QPoint& currentPosition)
{
    QWidget* topLevel = window();
    if (topLevel->isMaximized()) {
        topLevel->showNormal();
        topLevel->move(
            qMax(0, currentPosition.x() - topLevel->width() / 2),
            qMax(0, currentPosition.y() - 16));
    }
    m_windowDragOriginTopLeft = topLevel->pos();
    m_windowDragging = true;
}

void MarkdownWindowTitleBar::updateWindowDrag(
    const QPoint& currentPosition)
{
    if (!m_windowDragging) {
        return;
    }
    window()->move(
        m_windowDragOriginTopLeft
        + currentPosition - m_pendingWindowDragPosition);
}

void MarkdownWindowTitleBar::finishWindowDrag()
{
    m_windowDragging = false;
    m_windowDragPending = false;
    setApplicationDragTracking(false);
}

void MarkdownWindowTitleBar::setApplicationDragTracking(
    bool enabled)
{
    if (enabled == m_applicationDragFilterInstalled) {
        return;
    }
    if (enabled) {
        qApp->installEventFilter(this);
    } else {
        qApp->removeEventFilter(this);
    }
    m_applicationDragFilterInstalled = enabled;
}

bool MarkdownWindowTitleBar::eventFilter(
    QObject* watched, QEvent* event)
{
    auto* sourceWidget = qobject_cast<QWidget*>(watched);
    if (!sourceWidget) {
        return QToolBar::eventFilter(watched, event);
    }
    const bool sourceInsideTitleBar =
        sourceWidget == this || isAncestorOf(sourceWidget);
    if (!sourceInsideTitleBar
        && !m_windowDragPending && !m_windowDragging) {
        return QToolBar::eventFilter(watched, event);
    }

    QTabBar* tabBar = nullptr;
    QWidget* ancestor = sourceWidget;
    while (ancestor && ancestor != this) {
        if (qobject_cast<QToolButton*>(ancestor)) {
            return QToolBar::eventFilter(watched, event);
        }
        if (!tabBar) {
            tabBar = qobject_cast<QTabBar*>(ancestor);
        }
        ancestor = ancestor->parentWidget();
    }

    const QEvent::Type type = event->type();
    const bool isPress = type == QEvent::MouseButtonPress;
    const bool isDoubleClick = type == QEvent::MouseButtonDblClick;
    if (isPress || isDoubleClick) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        const QPoint globalPosition =
            globalMousePosition(mouseEvent);
        const bool blankTabArea =
            !tabBar
            || (tabBar->tabAt(
                    tabBar->mapFromGlobal(globalPosition)) < 0
                && !tabBar->childAt(
                    tabBar->mapFromGlobal(globalPosition)));
        if (mouseEvent->button() == Qt::LeftButton
            && blankTabArea) {
            if (isDoubleClick) {
                finishWindowDrag();
                m_lastWindowClickTimeMs = 0;
                toggleWindowMaximized();
                event->accept();
                return true;
            }
            if (beginWindowPress(mouseEvent)) {
                event->accept();
                return true;
            }
            setApplicationDragTracking(true);
            return false;
        }
        if (!isDoubleClick) {
            m_lastWindowClickTimeMs = 0;
            m_windowDragPending = false;
        }
    }
    if (event->type() == QEvent::MouseMove
        && m_windowDragPending) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if ((mouseEvent->buttons() & Qt::LeftButton)
            && crossedDragThreshold(
                m_pendingWindowDragPosition,
                globalMousePosition(mouseEvent))) {
            m_windowDragPending = false;
            m_lastWindowClickTimeMs = 0;
            setApplicationDragTracking(true);
            beginWindowDrag(globalMousePosition(mouseEvent));
            updateWindowDrag(globalMousePosition(mouseEvent));
            event->accept();
            return true;
        }
    }
    if (event->type() == QEvent::MouseMove
        && m_windowDragging) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->buttons() & Qt::LeftButton) {
            updateWindowDrag(globalMousePosition(mouseEvent));
            event->accept();
            return true;
        }
    }
    if (event->type() == QEvent::MouseButtonRelease) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (m_windowDragPending
            && (mouseEvent->button() == Qt::LeftButton)
            && crossedDragThreshold(
                m_pendingWindowDragPosition,
                globalMousePosition(mouseEvent))) {
            m_windowDragPending = false;
            m_lastWindowClickTimeMs = 0;
            setApplicationDragTracking(true);
            beginWindowDrag(globalMousePosition(mouseEvent));
            updateWindowDrag(globalMousePosition(mouseEvent));
            event->accept();
        }
        finishWindowDrag();
    }
    return QToolBar::eventFilter(watched, event);
}

void MarkdownWindowTitleBar::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !childAt(event->pos())) {
        if (beginWindowPress(event)) {
            event->accept();
            return;
        }
        setApplicationDragTracking(true);
        event->accept();
        return;
    }
    m_lastWindowClickTimeMs = 0;
    finishWindowDrag();
    QToolBar::mousePressEvent(event);
}

void MarkdownWindowTitleBar::mouseMoveEvent(QMouseEvent* event)
{
    if (m_windowDragPending
        && (event->buttons() & Qt::LeftButton)
        && crossedDragThreshold(
            m_pendingWindowDragPosition,
            globalMousePosition(event))) {
        m_windowDragPending = false;
        m_lastWindowClickTimeMs = 0;
        setApplicationDragTracking(true);
        beginWindowDrag(globalMousePosition(event));
        updateWindowDrag(globalMousePosition(event));
        event->accept();
        return;
    }
    if (m_windowDragging
        && (event->buttons() & Qt::LeftButton)) {
        updateWindowDrag(globalMousePosition(event));
        event->accept();
        return;
    }
    QToolBar::mouseMoveEvent(event);
}

void MarkdownWindowTitleBar::mouseReleaseEvent(QMouseEvent* event)
{
    finishWindowDrag();
    QToolBar::mouseReleaseEvent(event);
}

void MarkdownWindowTitleBar::mouseDoubleClickEvent(
    QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !childAt(event->pos())) {
        finishWindowDrag();
        m_lastWindowClickTimeMs = 0;
        toggleWindowMaximized();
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
