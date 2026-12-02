#pragma once

#include <nebula/relationship_graph/RelationshipGraphViewPlugin.h>

#include <QObject>
#include <QtPlugin>

class RelationshipGraphWebViewPlugin final
    : public QObject
    , public Nebula::RelationshipGraph::IViewPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(
        IID NebulaRelationshipGraphViewPlugin_iid
        FILE "plugin.json")
    Q_INTERFACES(Nebula::RelationshipGraph::IViewPlugin)

public:
    explicit RelationshipGraphWebViewPlugin(
        QObject* parent = nullptr);

    QString pluginId() const override;
    Nebula::RelationshipGraph::ViewWidget* createView(
        QWidget* parent) override;
};
