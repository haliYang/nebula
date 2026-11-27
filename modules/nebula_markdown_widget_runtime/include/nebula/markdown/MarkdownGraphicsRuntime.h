#pragma once
#include "nebula/plugin/MarkdownWidgetPlugin.h"
#include <QObject>
class MarkdownGraphicsRuntime final : public QObject
{
    Q_OBJECT
public:
    static MarkdownGraphicsRuntime* instance();
    bool usesPlugin() const;
    Nebula::Plugin::IMarkdownGraphicsView* createView(
        QGraphicsItem* parent,
        Nebula::Plugin::IMarkdownGraphicsViewHost* host);
    void destroyView(Nebula::Plugin::IMarkdownGraphicsView* view);
private:
    explicit MarkdownGraphicsRuntime(QObject* parent = nullptr);
    Nebula::Plugin::IMarkdownGraphicsViewPlugin* m_plugin = nullptr;
    QObject* m_pluginObject = nullptr;
};

