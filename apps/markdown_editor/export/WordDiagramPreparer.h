#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QList>
#include <QString>

#include <functional>

class MarkdownRuntime;
class QWidget;

struct PreparedMermaidDiagram
{
    QString source;
    QString pngBase64;
};

namespace WordDiagramPreparer {

void prepare(
    MarkdownRuntime* runtime,
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    QWidget* uiParent,
    std::function<void(
        const QList<PreparedMermaidDiagram>&,
        const QString&)> onReady);

} // namespace WordDiagramPreparer
