#pragma once

#include <QColor>
#include <QGraphicsItem>
#include <QString>
#include <QtPlugin>

namespace Nebula::Plugin {
inline constexpr int kMarkdownWidgetApiVersion = 1;

struct MarkdownWidgetTheme {
    QColor text;
    QColor title;
    QColor muted;
    QColor accent;
    QColor border;
    QColor codeBackground;
    QColor codeText;
    QColor success;
    QColor error;
    QString familySans;
    QString familyMono;
    QString bodySize;
    QString smallSize;
    QString codeSize;
    QString titleSize;
    QString smallRadius;
};

class IMarkdownGraphicsViewHost
{
public:
    virtual ~IMarkdownGraphicsViewHost() = default;
    virtual void markdownViewHeightChanged(qreal height) = 0;
    virtual bool markdownViewScrollRequested(int angleY, int pixelY) = 0;
};

class IMarkdownGraphicsView
{
public:
    virtual ~IMarkdownGraphicsView() = default;
    virtual QGraphicsItem* graphicsItem() = 0;
    virtual void setMarkdown(const QString& markdown,
                             qreal width, bool muted) = 0;
    virtual void setSurfaceColor(const QColor& color) = 0;
    virtual void setTheme(const MarkdownWidgetTheme& theme) = 0;
    virtual qreal contentHeight() const = 0;
    virtual QString plainText() const = 0;
};

class IMarkdownGraphicsViewPlugin
{
public:
    virtual ~IMarkdownGraphicsViewPlugin() = default;
    virtual IMarkdownGraphicsView* createView(
        QGraphicsItem* parent,
        IMarkdownGraphicsViewHost* host) = 0;
    virtual void destroyView(IMarkdownGraphicsView* view) = 0;
};
}

Q_DECLARE_INTERFACE(
    Nebula::Plugin::IMarkdownGraphicsViewPlugin,
    "org.nebula.chat.markdown-graphics-view/1.0")

