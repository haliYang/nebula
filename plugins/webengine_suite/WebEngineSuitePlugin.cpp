#include "WebEngineSuitePlugin.h"

#include "../../apps/markdown_editor/editor/WebEngineMarkdownEditor.h"
#include "../../apps/markdown_editor/export/MarkdownExportService.h"
#include "../../apps/markdown_editor/preview/WebPreviewController.h"

namespace {
class ExportBackendAdapter final
    : public QObject
    , public Nebula::WebEngineSuite::ExportBackend
{
    Q_OBJECT

public:
    ExportBackendAdapter(
        MarkdownRuntime* runtime,
        QWidget* uiParent,
        QObject* parent)
        : QObject(parent)
        , m_service(new MarkdownExportService(
              runtime, uiParent, this))
    {
        connect(
            m_service, &MarkdownExportService::completed,
            this, &ExportBackendAdapter::completed);
        connect(
            m_service, &MarkdownExportService::failed,
            this, &ExportBackendAdapter::failed);
    }

    QObject* object() override
    {
        return this;
    }

    bool exportHtml(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        const QString& path,
        const QColor& pageBackground) override
    {
        return m_service->exportHtml(
            markdown, options, path, pageBackground);
    }

    bool exportPdf(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        const QString& path,
        const QColor& pageBackground) override
    {
        return m_service->exportPdf(
            markdown, options, path, pageBackground);
    }

    bool exportMermaidSvg(
        const QString& svg, const QString& path) override
    {
        return m_service->exportMermaidSvg(svg, path);
    }

signals:
    void completed(const QString& path);
    void failed(const QString& path, const QString& message);

private:
    MarkdownExportService* m_service = nullptr;
};
} // namespace

WebEngineSuitePlugin::WebEngineSuitePlugin(QObject* parent)
    : QObject(parent)
{
}

QString WebEngineSuitePlugin::pluginId() const
{
    return QStringLiteral("webengine-suite");
}

Nebula::WebEngineSuite::PreviewBackend*
WebEngineSuitePlugin::createPreview(
    MarkdownRuntime* runtime,
    QWidget* parent,
    QObject* owner)
{
    return new WebPreviewController(runtime, parent, owner);
}

Nebula::WebEngineSuite::LiveEditorBackend*
WebEngineSuitePlugin::createLiveEditor(
    QWidget* parent, QObject* owner)
{
    return new WebEngineMarkdownEditor(parent, owner);
}

Nebula::WebEngineSuite::ExportBackend*
WebEngineSuitePlugin::createExporter(
    MarkdownRuntime* runtime,
    QWidget* uiParent,
    QObject* owner)
{
    return new ExportBackendAdapter(runtime, uiParent, owner);
}

#include "WebEngineSuitePlugin.moc"
