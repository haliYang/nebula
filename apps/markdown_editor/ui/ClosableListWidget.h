#pragma once

#include <QIcon>
#include <QListWidget>

#include <functional>

class ClosableListDelegate;
class QContextMenuEvent;

class ClosableListWidget final : public QListWidget
{
public:
    using CloseHandler = std::function<void(int)>;
    using ContextMenuHandler =
        std::function<void(int, const QPoint&)>;

    explicit ClosableListWidget(QWidget* parent = nullptr);

    void setCloseHandler(CloseHandler handler)
    {
        m_closeHandler = std::move(handler);
    }

    void setAlwaysShowClose(bool always)
    {
        m_alwaysShowClose = always;
        viewport()->update();
    }

    bool alwaysShowClose() const
    {
        return m_alwaysShowClose;
    }

    int hoveredRow() const
    {
        return m_hoveredRow;
    }

    void setCloseIcon(const QIcon& icon)
    {
        m_closeIcon = icon;
        viewport()->update();
    }

    const QIcon& closeIcon() const
    {
        return m_closeIcon;
    }

    bool hoveredCloseButton() const
    {
        return m_hoveredCloseButton;
    }

    void setContextMenuHandler(ContextMenuHandler handler)
    {
        m_contextMenuHandler = std::move(handler);
    }

    QRect closeButtonRect(const QRect& itemRect) const;

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;

private:
    ClosableListDelegate* m_delegate;
    CloseHandler m_closeHandler;
    ContextMenuHandler m_contextMenuHandler;
    QIcon m_closeIcon;
    int m_hoveredRow = -1;
    bool m_alwaysShowClose = false;
    bool m_hoveredCloseButton = false;
};
