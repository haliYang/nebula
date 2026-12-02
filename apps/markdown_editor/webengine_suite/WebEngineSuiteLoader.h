#pragma once

#include "WebEngineSuiteApi.h"

class QPluginLoader;

namespace Nebula::WebEngineSuite {

class Loader final
{
public:
    Loader();
    ~Loader();

    IPlugin* plugin();
    PreviewBackend* createPreview(
        MarkdownRuntime* runtime,
        QWidget* parent,
        QObject* owner);
    LiveEditorBackend* createLiveEditor(
        QWidget* parent, QObject* owner);
    ExportBackend* createExporter(
        MarkdownRuntime* runtime,
        QWidget* uiParent,
        QObject* owner);

    QString errorString() const;

private:
    bool discover();

    QPluginLoader* m_loader = nullptr;
    IPlugin* m_plugin = nullptr;
    QString m_error;
    bool m_discoveryAttempted = false;
    bool m_unavailable = false;
};

Loader& webEngineSuiteLoader();

} // namespace Nebula::WebEngineSuite
