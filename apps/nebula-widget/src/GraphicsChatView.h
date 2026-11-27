#pragma once

#include "nebula/chat/ChatTypes.h"

#include <QGraphicsView>
#include <QVector>

class GraphicsEmptyStateItem;
class GraphicsMessageItem;
class QContextMenuEvent;
class QGraphicsScene;
class QResizeEvent;
class QTimer;

/**
 * @brief 右侧消息流的 QGraphicsView 容器。
 *
 * 负责场景、消息项垂直布局、最大内容宽度、自动跟随滚动、图形空状态
 * 和消息右键复制菜单。输入框与侧栏仍使用 Widgets，以保留成熟输入法支持。
 */
class GraphicsChatView : public QGraphicsView
{
    Q_OBJECT

public:
    explicit GraphicsChatView(QWidget* parent = nullptr);

    /// 创建并追加消息项；返回对象归 scene 所有。
    GraphicsMessageItem* addMessage(
        ChatRole role, const QString& content = QString());
    /// 清空消息但保留空状态项。
    void clearMessages();
    void setEmptyStateVisible(bool visible);
    /// 仅在用户仍位于底部附近时跟随新内容滚动。
    void scrollToBottom();
    void setFollowingOutput(bool follow);

signals:
    void retryRequested();
    void suggestionChosen(const QString& prompt);

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    /// 合并 resize、流式高度变化和初始布局。
    void scheduleLayout();
    void layoutItems();
    void applyTheme();

    QGraphicsScene* m_scene;
    QVector<GraphicsMessageItem*> m_messages;
    GraphicsEmptyStateItem* m_emptyState;
    QTimer* m_layoutTimer;
    bool m_following = true;
    bool m_autoScrolling = false;
};


