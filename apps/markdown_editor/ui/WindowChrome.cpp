#include "WindowChrome.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QApplication>
#include <QDateTime>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QTabBar>
#include <QTimer>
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

void MarkdownWindowTitleBar::changeEvent(QEvent* event)
{
    QToolBar::changeEvent(event);
    if (event->type() == QEvent::StyleChange && layout()) {
        layout()->setContentsMargins(2, 0, 2, 0);
    }
}

void MarkdownWindowTitleBar::paintEvent(QPaintEvent* event)
{
    QToolBar::paintEvent(event);
    if (height() <= 0 || width() <= 0) {
        return;
    }
    QPainter painter(this);
    const QColor border = DesignThemeManager::instance()->color(
        QStringLiteral("appBorder"),
        QColor(QStringLiteral("#2A323D")));
    painter.fillRect(
        QRect(0, height() - 1, width(), 1), border);
}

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
        emit windowRestoreStarted();
        topLevel->showNormal();
    } else {
        topLevel->showMaximized();
    }
    QTimer::singleShot(0, this, [this] {
        emit windowGeometrySettled();
    });
}

void MarkdownWindowTitleBar::beginWindowDrag(
    const QPoint& currentPosition)
{
    QWidget* topLevel = window();
    if (topLevel->isMaximized()) {
        const QRect maximizedGeometry = topLevel->geometry();
        const QPoint grabPosition =
            m_pendingWindowDragPosition;
        const qreal relativeX = maximizedGeometry.width() > 0
            ? static_cast<qreal>(
                  grabPosition.x() - maximizedGeometry.left())
                  / maximizedGeometry.width()
            : 0.5;
        const qreal relativeY = maximizedGeometry.height() > 0
            ? static_cast<qreal>(
                  grabPosition.y() - maximizedGeometry.top())
                  / maximizedGeometry.height()
            : 0.0;
        emit windowRestoreStarted();
        m_pendingWindowDragPosition = currentPosition;
        m_lastWindowDragPosition = currentPosition;
        m_windowDragging = true;
        m_restoringWindow = true;
        topLevel->showNormal();
        QTimer::singleShot(0, this, [this, relativeX, relativeY] {
            if (!m_windowDragging || !m_restoringWindow) {
                return;
            }
            QWidget* restoredWindow = window();
            const QSize normalSize = restoredWindow->size();
            int targetX = m_lastWindowDragPosition.x()
                - qRound(relativeX * normalSize.width());
            int targetY = m_lastWindowDragPosition.y()
                - qRound(relativeY * normalSize.height());
            m_windowDragOriginTopLeft = QPoint(targetX, targetY);
            m_restoringWindow = false;
            restoredWindow->move(targetX, targetY);
        });
        return;
    }
    m_windowDragOriginTopLeft = topLevel->pos();
    m_pendingWindowDragPosition = currentPosition;
    m_lastWindowDragPosition = currentPosition;
    m_restoringWindow = false;
    m_windowDragging = true;
}

void MarkdownWindowTitleBar::updateWindowDrag(
    const QPoint& currentPosition)
{
    if (!m_windowDragging) {
        return;
    }
    m_lastWindowDragPosition = currentPosition;
    if (m_restoringWindow) {
        return;
    }
    window()->move(
        m_windowDragOriginTopLeft
        + currentPosition - m_pendingWindowDragPosition);
}

void MarkdownWindowTitleBar::finishWindowDrag()
{
    const bool wasDragging =
        m_windowDragging || m_windowDragPending;
    m_windowDragging = false;
    m_windowDragPending = false;
    m_restoringWindow = false;
    setApplicationDragTracking(false);
    if (wasDragging) {
        emit windowGeometrySettled();
    }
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
    bool titleBarDragSurface =
        sourceWidget->property(
            "nebulaTitleBarDragSurface").toBool();
    if (!sourceInsideTitleBar && !titleBarDragSurface
        && !m_windowDragPending && !m_windowDragging) {
        return QToolBar::eventFilter(watched, event);
    }

    QTabBar* tabBar = nullptr;
    QWidget* ancestor = sourceWidget;
    while (ancestor && ancestor != this) {
        if (ancestor->property(
                "nebulaTitleBarDragSurface").toBool()) {
            titleBarDragSurface = true;
        }
        if (qobject_cast<QToolButton*>(ancestor)) {
            return QToolBar::eventFilter(watched, event);
        }
        if (!tabBar) {
            tabBar = qobject_cast<QTabBar*>(ancestor);
        }
        ancestor = ancestor->parentWidget();
    }
    if (!sourceInsideTitleBar && !titleBarDragSurface) {
        return QToolBar::eventFilter(watched, event);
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

MarkdownWindowShadow::MarkdownWindowShadow(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("MarkdownWindowShadow"));
    setWindowFlags(
        Qt::Tool
        | Qt::FramelessWindowHint
        | Qt::WindowTransparentForInput
        | Qt::WindowDoesNotAcceptFocus
        | Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
}

void MarkdownWindowShadow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);

    constexpr int margin = 20;
    constexpr int spread = 16;
    const QRectF surface(
        margin, margin + 3,
        qMax(0, width() - margin * 2),
        qMax(0, height() - margin * 2));
    if (surface.isEmpty()) {
        return;
    }

    for (int distance = spread; distance >= 1; --distance) {
        const qreal progress =
            1.0 - static_cast<qreal>(distance) / (spread + 1);
        const int alpha = qRound(4.0 + progress * progress * 82.0);
        painter.setPen(QPen(
            QColor(0, 0, 0, alpha), 1.5));
        painter.drawRoundedRect(
            surface.adjusted(
                -distance * 0.55,
                -distance * 0.55,
                distance * 0.55,
                distance * 0.55),
            12.0 + distance * 0.55,
            12.0 + distance * 0.55);
    }
}
