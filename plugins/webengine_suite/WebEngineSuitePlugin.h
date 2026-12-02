#pragma once

#include "../../apps/markdown_editor/webengine_suite/WebEngineSuiteApi.h"

#include <QObject>
#include <QtPlugin>

class WebEngineSuitePlugin final
    : public QObject
    , public Nebula::WebEngineSuite::IPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(
        IID NebulaWebEngineSuitePlugin_iid
        FILE "plugin.json")
    Q_INTERFACES(Nebula::WebEngineSuite::IPlugin)

public:
    explicit WebEngineSuitePlugin(QObject* parent = nullptr);

    QString pluginId() const override;
    Nebula::WebEngineSuite::PreviewBackend* createPreview(
        MarkdownRuntime* runtime,
        QWidget* parent,
        QObject* owner) override;
    Nebula::WebEngineSuite::LiveEditorBackend* createLiveEditor(
        QWidget* parent, QObject* owner) override;
    Nebula::WebEngineSuite::ExportBackend* createExporter(
        MarkdownRuntime* runtime,
        QWidget* uiParent,
        QObject* owner) override;
};
