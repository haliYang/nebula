#pragma once

#include <QPoint>
#include <QToolBar>
#include <QWidget>

class MarkdownWindowTitleBar final : public QToolBar
{
    Q_OBJECT

public:
    using QToolBar::QToolBar;
    void toggleWindowMaximized();

signals:
    void windowRestoreStarted();
    void windowGeometrySettled();

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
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

    QPoint m_pendingWindowDragPosition;
    QPoint m_windowDragOriginTopLeft;
    QPoint m_lastWindowDragPosition;
    QPoint m_lastWindowClickPosition;
    qint64 m_lastWindowClickTimeMs = 0;
    bool m_windowDragPending = false;
    bool m_windowDragging = false;
    bool m_restoringWindow = false;
    bool m_applicationDragFilterInstalled = false;
};

class MarkdownWindowBorderOverlay final : public QWidget
{
public:
    explicit MarkdownWindowBorderOverlay(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
};

class MarkdownWindowShadow final : public QWidget
{
public:
    explicit MarkdownWindowShadow(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
};
