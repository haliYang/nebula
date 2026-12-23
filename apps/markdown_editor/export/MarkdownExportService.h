#pragma once

#include <nebula/markdown/MarkdownRenderer.h>
#include "WordDiagramPreparer.h"

#include <QColor>
#include <QList>
#include <QObject>
#include <QUrl>

#include <functional>

class MarkdownRuntime;
class QWebEnginePage;
class QWidget;
namespace Nebula::WebEngineSuite {
class ExportBackend;
}

class MarkdownExportService final : public QObject
{
    Q_OBJECT

public:
    explicit MarkdownExportService(
        MarkdownRuntime* runtime,
        QWidget* uiParent,
        QObject* parent = nullptr);

    bool exportHtml(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        const QString& path,
        const QColor& pageBackground);
    bool exportPdf(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        const QString& path,
        const QColor& pageBackground);
    bool exportMermaidSvg(
        const QString& svg, const QString& path);
    void prepareMermaidDiagrams(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        std::function<void(
            const QList<PreparedMermaidDiagram>&,
            const QString&)> onReady);

    static QString exportFilePath(
        const QString& currentFile, const QString& suffix);

signals:
    void completed(const QString& path);
    void failed(const QString& path, const QString& message);

private:
    bool ensureExportBackend();
    void renderPage(
        const QString& document,
        const QUrl& baseUrl,
        const QColor& background,
        std::function<void(QWebEnginePage*)> onReady,
        std::function<void(const QString&)> onError = {});

    MarkdownRuntime* m_runtime = nullptr;
    QWidget* m_uiParent = nullptr;
    Nebula::WebEngineSuite::ExportBackend* m_exportBackend = nullptr;
    bool m_exportBackendResolved = false;
};
