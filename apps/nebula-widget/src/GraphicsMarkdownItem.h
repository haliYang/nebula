#pragma once

#include "MarkdownDisplayItem.h"

#include <QVector>

class QGraphicsTextItem;
class QTextDocument;

/**
 * @brief 在 QGraphicsScene 中显示一段安全 Markdown。
 *
 * 使用 QTextDocument::setMarkdown 解析 GFM，再对代码块补充主题字符格式。
 * 该 item 支持鼠标选择与 HTTP/HTTPS 链接，但绘制时不显示系统焦点虚线框。
 */
class GraphicsMarkdownItem : public MarkdownDisplayItem
{
    Q_OBJECT

public:
    explicit GraphicsMarkdownItem(QGraphicsItem* parent = nullptr);

    QRectF boundingRect() const override;
    void paint(QPainter* painter,
               const QStyleOptionGraphicsItem* option,
               QWidget* widget = nullptr) override;

    /// 设置 Markdown 和固定文本宽度；muted 用于思考过程等次级文本。
    void setMarkdown(const QString& markdown,
                     qreal width,
                     bool muted = false) override;
    /// 供卡片布局系统读取当前文档高度。
    qreal contentHeight() const override;
    QString plainText() const override;
    /// 兼容测试和调用方使用的旧名称。
    qreal documentHeight() const { return contentHeight(); }
    QString toPlainText() const { return plainText(); }
    /// 主题变化时重新解析文档颜色和代码格式。
    void applyTheme() override;

private:
    /// 识别围栏代码块并统一字符、行和背景格式。
    void styleCodeBlocks(QTextDocument* document);

    QString m_markdown;
    QGraphicsTextItem* m_textItem;
    qreal m_width = 0;
    qreal m_height = 0;
    bool m_muted = false;
    /// 连续代码块的整体矩形；由父 item 先铺底，避免行间露出主画布颜色。
    QVector<QRectF> m_codeBackgroundRects;
};


