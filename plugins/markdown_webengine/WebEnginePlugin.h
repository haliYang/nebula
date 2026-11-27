#pragma once
#include "nebula/plugin/MarkdownWidgetPlugin.h"
#include <QObject>
#include <QtPlugin>
class WebEnginePlugin final : public QObject,
    public Nebula::Plugin::IMarkdownGraphicsViewPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.nebula.chat.markdown-graphics-view/1.0" FILE "plugin.json")
    Q_INTERFACES(Nebula::Plugin::IMarkdownGraphicsViewPlugin)
public:
    explicit WebEnginePlugin(QObject* parent = nullptr);
    Nebula::Plugin::IMarkdownGraphicsView* createView(
        QGraphicsItem* parent,
        Nebula::Plugin::IMarkdownGraphicsViewHost* host) override;
    void destroyView(Nebula::Plugin::IMarkdownGraphicsView* view) override;
};

