#include "WebEnginePlugin.h"
#include "WebEngineMarkdownItem.h"
WebEnginePlugin::WebEnginePlugin(QObject* parent) : QObject(parent) {}
Nebula::Plugin::IMarkdownGraphicsView* WebEnginePlugin::createView(
    QGraphicsItem* parent, Nebula::Plugin::IMarkdownGraphicsViewHost* host)
{
    Nebula::Plugin::MarkdownWidgetTheme theme;
    return new WebEngineMarkdownItem(parent, host, theme);
}
void WebEnginePlugin::destroyView(Nebula::Plugin::IMarkdownGraphicsView* view)
{
    delete view;
}

