#include "MarkdownExportService.h"
#include "WordDiagramPreparer.h"

#include "../app/StartupTrace.h"
#include "../webengine_suite/WebEngineSuiteLoader.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

#include <utility>

MarkdownExportService::MarkdownExportService(
    MarkdownRuntime* runtime,
    QWidget* uiParent,
    QObject* parent)
    : QObject(parent)
    , m_runtime(runtime)
    , m_uiParent(uiParent)
{
}

bool MarkdownExportService::ensureExportBackend()
{
    if (m_exportBackendResolved) {
        return m_exportBackend != nullptr;
    }
    m_exportBackendResolved = true;
    m_exportBackend =
        Nebula::WebEngineSuite::webEngineSuiteLoader().createExporter(
            m_runtime, m_uiParent, this);
    StartupTrace::mark(
        m_exportBackend
            ? QStringLiteral("webengine_export.created")
            : QStringLiteral("webengine_export.unavailable"));
    if (m_exportBackend) {
        QObject* backendObject = m_exportBackend->object();
        connect(
            backendObject, SIGNAL(completed(QString)),
            this, SIGNAL(completed(QString)));
        connect(
            backendObject, SIGNAL(failed(QString,QString)),
            this, SIGNAL(failed(QString,QString)));
    }
    return m_exportBackend != nullptr;
}

bool MarkdownExportService::exportHtml(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const QString& path,
    const QColor& pageBackground)
{
    if (ensureExportBackend()) {
        return m_exportBackend->exportHtml(
            markdown, options, path, pageBackground);
    }
    if (!m_runtime || path.isEmpty()) {
        return false;
    }
    const QString document = QStringLiteral(
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<style>html,body{margin:0;padding:0;background:%1;}"
        "body{max-width:960px;margin:0 auto;padding:32px 48px;"
        "box-sizing:border-box;font-family:'Microsoft YaHei UI',sans-serif;}"
        "pre{overflow:auto;}img{max-width:100%;}</style></head>"
        "<body>%2</body></html>")
        .arg(
            pageBackground.name(),
            m_runtime->renderHtml(markdown, options));
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(document.toUtf8()) < 0
        || !file.commit()) {
        emit failed(path, tr("无法写入 HTML 文件。"));
        return false;
    }
    emit completed(path);
    return true;
}

bool MarkdownExportService::exportPdf(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const QString& path,
    const QColor& pageBackground)
{
    if (ensureExportBackend()) {
        return m_exportBackend->exportPdf(
            markdown, options, path, pageBackground);
    }
    emit failed(path, tr("PDF 导出需要 WebEngine 套件插件。"));
    return false;
}

bool MarkdownExportService::exportMermaidSvg(
    const QString& svg, const QString& path)
{
    if (svg.trimmed().isEmpty() || path.isEmpty()) {
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(svg.toUtf8()) < 0
        || !file.commit()) {
        emit failed(path, tr("无法写入 SVG 文件。"));
        return false;
    }
    emit completed(path);
    return true;
}

void MarkdownExportService::prepareMermaidDiagrams(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    std::function<void(
        const QList<PreparedMermaidDiagram>&,
        const QString&)> onReady)
{
    WordDiagramPreparer::prepare(
        m_runtime,
        markdown,
        options,
        m_uiParent,
        std::move(onReady));
}

QString MarkdownExportService::exportFilePath(
    const QString& currentFile, const QString& suffix)
{
    const QFileInfo source(currentFile);
    QString directory = source.absolutePath();
    if (directory.isEmpty()) {
        directory = QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation);
    }
    if (directory.isEmpty()) {
        directory = QDir::homePath();
    }
    QString baseName = source.completeBaseName();
    if (baseName.isEmpty()) {
        baseName = QStringLiteral("markdown-export");
    }
    return QDir(directory).filePath(
        baseName + QLatin1Char('.') + suffix);
}
