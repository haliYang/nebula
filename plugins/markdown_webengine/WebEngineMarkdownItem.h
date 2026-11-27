#pragma once

#include "nebula/plugin/MarkdownWidgetPlugin.h"

#include <QGraphicsObject>

class QGraphicsProxyWidget;
class QTimer;
class QWheelEvent;
class QWebEngineView;
class QWebChannel;
class WebMarkdownBridge;

/**
 * @brief 使用 Qt WebEngine 渲染 Markdown HTML 的实验后端。
 *
 * 每个实例拥有一个 QWebEngineView，并通过 QGraphicsProxyWidget 放入消息
 * 场景。页面只加载经过 md4c 处理的本地 HTML，禁止本地/远程资源访问。
 */
class WebEngineMarkdownItem : public QGraphicsObject
    , public Nebula::Plugin::IMarkdownGraphicsView
{
    Q_OBJECT

public:
    WebEngineMarkdownItem(
        QGraphicsItem* parent,
        Nebula::Plugin::IMarkdownGraphicsViewHost* host,
        const Nebula::Plugin::MarkdownWidgetTheme& theme);

    QRectF boundingRect() const override;
    void paint(QPainter*, const QStyleOptionGraphicsItem*, QWidget*) override {}
    QGraphicsItem* graphicsItem() override { return this; }
    void setMarkdown(const QString& markdown,
                     qreal width,
                     bool muted = false) override;
    void setSurfaceColor(const QColor& color) override;
    void setTheme(const Nebula::Plugin::MarkdownWidgetTheme& theme) override;
    qreal contentHeight() const override;
    QString plainText() const override;

private:
    void scheduleRender();
    void renderPage();
    void updateDocumentHeight();
    bool forwardWheelToChat(QWheelEvent* event);
    QString buildHtmlDocument(const QString& bodyHtml) const;
    QString buildThemeCss(bool muted) const;
    QString enhancementScript() const;
    QString themeColor(const QString& path, const QColor& fallback) const;
    QString themeText(const QString& path, const QString& fallback) const;

    QString m_markdown;
    QString m_plainText;
    qreal m_width = 0;
    qreal m_height = 64;
    bool m_muted = false;
    bool m_pageReady = false;
    bool m_fullReload = true;
    QColor m_surfaceColor;
    QWebEngineView* m_view;
    QGraphicsProxyWidget* m_proxy;
    QWebChannel* m_channel;
    WebMarkdownBridge* m_bridge;
    QTimer* m_renderTimer;
    Nebula::Plugin::IMarkdownGraphicsViewHost* m_host;
    Nebula::Plugin::MarkdownWidgetTheme m_theme;
};


