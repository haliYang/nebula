#pragma once

#include <QPoint>
#include <QToolBar>
#include <QWidget>

class MarkdownWindowTitleBar final : public QToolBar
{
public:
    using QToolBar::QToolBar;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    bool beginWindowPress(QMouseEvent* event);
    void beginWindowDrag(const QPoint& currentPosition);
    void updateWindowDrag(const QPoint& currentPosition);
    void finishWindowDrag();
    void setApplicationDragTracking(bool enabled);
    void toggleWindowMaximized();

    QPoint m_pendingWindowDragPosition;
    QPoint m_windowDragOriginTopLeft;
    QPoint m_lastWindowClickPosition;
    qint64 m_lastWindowClickTimeMs = 0;
    bool m_windowDragPending = false;
    bool m_windowDragging = false;
    bool m_applicationDragFilterInstalled = false;
};

class MarkdownWindowBorderOverlay final : public QWidget
{
public:
    explicit MarkdownWindowBorderOverlay(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
};
