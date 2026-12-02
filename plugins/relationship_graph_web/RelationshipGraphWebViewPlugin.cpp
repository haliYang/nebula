#include "RelationshipGraphWebViewPlugin.h"

#include "RelationshipGraphWebView.h"

RelationshipGraphWebViewPlugin::RelationshipGraphWebViewPlugin(
    QObject* parent)
    : QObject(parent)
{
}

QString RelationshipGraphWebViewPlugin::pluginId() const
{
    return QStringLiteral("relationship-graph-web");
}

Nebula::RelationshipGraph::ViewWidget*
RelationshipGraphWebViewPlugin::createView(QWidget* parent)
{
    return new RelationshipGraphWebView(parent);
}
