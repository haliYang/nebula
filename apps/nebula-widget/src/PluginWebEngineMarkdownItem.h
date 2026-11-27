#pragma once
#include "MarkdownDisplayItem.h"
#include "nebula/plugin/MarkdownWidgetPlugin.h"
class PluginWebEngineMarkdownItem final : public MarkdownDisplayItem,
    public Nebula::Plugin::IMarkdownGraphicsViewHost
{
    Q_OBJECT
public:
    explicit PluginWebEngineMarkdownItem(QGraphicsItem* parent = nullptr);
    ~PluginWebEngineMarkdownItem() override;
    QRectF boundingRect() const override;
    void setMarkdown(const QString&, qreal, bool = false) override;
    void setSurfaceColor(const QColor&) override;
    qreal contentHeight() const override;
    QString plainText() const override;
    void applyTheme() override;
    void markdownViewHeightChanged(qreal height) override;
    bool markdownViewScrollRequested(int angleY, int pixelY) override;
private:
    Nebula::Plugin::IMarkdownGraphicsView* m_view = nullptr;
    qreal m_width = 0;
    qreal m_height = 64;
};

