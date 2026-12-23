#include "MarkdownExportService.h"

#include "../preview/PreviewDocumentBuilder.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

MarkdownExportService::MarkdownExportService(
    MarkdownRuntime* runtime,
    QWidget* uiParent,
    QObject* parent)
    : QObject(parent)
    , m_runtime(runtime)
    , m_uiParent(uiParent)
{
}

bool MarkdownExportService::exportHtml(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const QString& path,
    const QColor& pageBackground)
{
    if (path.isEmpty() || !m_runtime) {
        return false;
    }
    const QString body =
        m_runtime->renderHtml(markdown, options);
    const QString document = QStringLiteral(
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<style>html,body{margin:0;padding:0;background:%1;}"
        "body{max-width:960px;margin:0 auto;padding:32px 48px;"
        "box-sizing:border-box;font-family:'Microsoft YaHei UI',sans-serif;}"
        "pre{overflow:auto;}img{max-width:100%;}</style></head>"
        "<body>%2</body></html>")
        .arg(pageBackground.name(), body);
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
    const QString&,
    const MarkdownRenderer::RenderOptions&,
    const QString& path,
    const QColor&)
{
    emit failed(
        path, tr("PDF 导出需要完整版 WebEngine。"));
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
    const QString&,
    const MarkdownRenderer::RenderOptions&,
    std::function<void(
        const QList<PreparedMermaidDiagram>&,
        const QString&)> onReady)
{
    // Lite builds do not bundle WebEngine or Mermaid. The converter keeps
    // diagram fences as readable code and reports them in its warnings.
    onReady({}, {});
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
