#pragma once

#include "nebula/chat/ChatTypes.h"

#include <QColor>
#include <QGraphicsObject>

class MarkdownDisplayItem;
class QGraphicsSceneHoverEvent;
class QGraphicsSceneMouseEvent;
class QPainter;
class QTimer;

/**
 * @brief 一条消息的原生图形卡片。
 *
 * 该类自行绘制角色、圆角背景、阴影、操作区域和思考面板，并使用两个
 * GraphicsMarkdownItem 分别承载正文和思考内容。它只负责显示与命中测试，
 * 会话数据和请求状态仍由 MainWindow 管理。
 */
class GraphicsMessageItem : public QGraphicsObject
{
    Q_OBJECT

public:
    explicit GraphicsMessageItem(
        ChatRole role, QGraphicsItem* parent = nullptr);

    QRectF boundingRect() const override;
    void paint(QPainter* painter,
               const QStyleOptionGraphicsItem* option,
               QWidget* widget = nullptr) override;

    /// 内容变化不会立即解析 Markdown，而是通过短定时器合并高频流式回调。
    void setContent(const QString& markdown);
    void appendContent(const QString& text);
    void setReasoning(const QString& markdown);
    void appendReasoning(const QString& text);
    void setStreaming(bool streaming);
    void setError(const QString& message);
    void setRetryVisible(bool visible);

    QString content() const;
    QString reasoning() const;
    ChatRole role() const;

    /// 在给定可用宽度下重新排版，并返回卡片总高度。
    qreal layoutAt(qreal width);

signals:
    void heightChanged();
    void retryRequested();

protected:
    void hoverMoveEvent(QGraphicsSceneHoverEvent* event) override;
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override;
    void mousePressEvent(QGraphicsSceneMouseEvent* event) override;

private:
    /// 绘制类操作的小型命中目标，避免为每个文字按钮创建 Widget。
    enum class HoverTarget {
        None,
        Copy,
        Retry,
        Reasoning
    };

    /// 合并流式增量和主题刷新产生的重复布局请求。
    void scheduleRelayout();
    QFont font(const QString& sizeToken, int fallback, int weight = -1) const;
    QColor themeColor(const QString& token, const QColor& fallback) const;
    QColor surfaceColor() const;
    QColor reasoningSurfaceColor() const;
    QRectF actionRect(const QString& text, qreal right) const;
    void updateActionRects();
    void markContentDirty();
    void setHoverTarget(HoverTarget target);

    ChatRole m_role;
    QString m_content;
    QString m_reasoning;
    QString m_statusText;
    qreal m_width = 640;
    qreal m_height = 80;
    qreal m_contentWidth = 0;
    qreal m_contentHeight = 0;
    qreal m_reasoningHeight = 0;
    qreal m_contentY = 0;
    qreal m_reasoningY = 0;
    bool m_streaming = false;
    bool m_error = false;
    bool m_retryVisible = false;
    bool m_reasoningExpanded = false;
    bool m_reasoningWasExpanded = false;
    bool m_contentDirty = true;
    bool m_reasoningDirty = true;
    bool m_widthDirty = true;
    HoverTarget m_hoverTarget = HoverTarget::None;

    MarkdownDisplayItem* m_contentItem;
    MarkdownDisplayItem* m_reasoningItem;
    QTimer* m_relayoutTimer;
    QTimer* m_copyFeedbackTimer;
    bool m_copyFeedback = false;

    QRectF m_copyRect;
    QRectF m_retryRect;
    QRectF m_reasoningToggleRect;
};


