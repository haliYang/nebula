#pragma once

#include <QColor>
#include <QGraphicsObject>

class QPainter;
class QStyleOptionGraphicsItem;
class QWidget;

/**
 * @brief 消息卡中可替换的 Markdown 显示后端。
 *
 * 原生 QTextDocument 和 WebEngine 实现的尺寸变化都是异步/动态的，因此
 * 统一通过 contentHeightChanged 通知消息卡重新计算整体布局。
 */
class MarkdownDisplayItem : public QGraphicsObject
{
    Q_OBJECT

public:
    explicit MarkdownDisplayItem(QGraphicsItem* parent = nullptr)
        : QGraphicsObject(parent)
    {
    }

    void paint(QPainter* painter,
               const QStyleOptionGraphicsItem* option,
               QWidget* widget = nullptr) override
    {
        Q_UNUSED(painter)
        Q_UNUSED(option)
        Q_UNUSED(widget)
    }

    virtual void setMarkdown(
        const QString& markdown, qreal width, bool muted = false) = 0;
    /**
     * @brief 同步消息卡的绘制表面色。
     *
     * 原生 QGraphicsTextItem 本身不填充矩形背景，因此默认实现无需处理。
     * WebEngine 这类嵌入原生 Widget 的后端必须使用同一颜色自绘页面，
     * 否则 Chromium 的合成底色会与父卡片出现可见差异。
     */
    virtual void setSurfaceColor(const QColor& color)
    {
        Q_UNUSED(color)
    }
    virtual qreal contentHeight() const = 0;
    virtual QString plainText() const = 0;
    virtual void applyTheme() = 0;

signals:
    void contentHeightChanged();
};


