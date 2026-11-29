#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QColor>
#include <QObject>
#include <QUrl>

class MarkdownRuntime;
class QWebEnginePage;
class QWidget;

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

    static QString exportFilePath(
        const QString& currentFile, const QString& suffix);

signals:
    void completed(const QString& path);
    void failed(const QString& path, const QString& message);

private:
    void renderPage(
        const QString& document,
        const QUrl& baseUrl,
        const QColor& background,
        std::function<void(QWebEnginePage*)> onReady);

    MarkdownRuntime* m_runtime = nullptr;
    QWidget* m_uiParent = nullptr;
};
