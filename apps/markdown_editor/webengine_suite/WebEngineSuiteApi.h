#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QColor>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVariant>
#include <QtPlugin>

class MarkdownRuntime;
class QObject;
class QWidget;

namespace Nebula::WebEngineSuite {

class PreviewBackend
{
public:
    virtual ~PreviewBackend() = default;

    virtual QObject* object() = 0;
    virtual QWidget* view() const = 0;
    virtual QWidget* devToolsView() const = 0;
    virtual QUrl pdfSource() const = 0;
    virtual qreal scrollRatio() const = 0;

    virtual void setBackground(const QColor& color) = 0;
    virtual void setDocumentCss(const QString& css) = 0;
    virtual void setScrollRatio(qreal ratio) = 0;
    virtual void invalidateShell() = 0;
    virtual void renderMarkdown(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options) = 0;
    virtual void renderHtmlDocument(
        const QString& html, const QUrl& baseUrl) = 0;
    virtual void renderPdfDocument(const QUrl& source) = 0;
    virtual void goBack() = 0;
    virtual bool canGoBack() const = 0;
    virtual void goForward() = 0;
    virtual bool canGoForward() const = 0;
    virtual void reload() = 0;
    virtual void reloadSource() = 0;
    virtual void navigateTo(const QUrl& url) = 0;
    virtual void startFastPreviewFromSource(
        const QString& markdown,
        bool autoAppend,
        const MarkdownRenderer::RenderOptions& options) = 0;
    virtual void scrollToHeading(int headingIndex) = 0;
    virtual void showDevTools(bool visible) = 0;
    virtual bool isFastMode() const = 0;
    virtual int fastRenderedCount() const = 0;
};

class LiveEditorBackend
{
public:
    virtual ~LiveEditorBackend() = default;

    virtual QObject* object() = 0;
    virtual QWidget* widget() const = 0;
    virtual bool isReady() const = 0;
    virtual void setDocument(
        const QString& stateId,
        const QString& text,
        const QUrl& baseUrl,
        const QJsonObject& theme) = 0;
    virtual void setTheme(const QJsonObject& theme) = 0;
    virtual void focus() = 0;
    virtual void scrollToSourceLine(
        int line, int lineCount) = 0;
    virtual void applyCommand(
        const QString& command,
        const QVariant& argument = QVariant()) = 0;
    virtual void flush() = 0;
    virtual void removeState(const QString& stateId) = 0;
};

class ExportBackend
{
public:
    virtual ~ExportBackend() = default;

    virtual QObject* object() = 0;
    virtual bool exportHtml(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        const QString& path,
        const QColor& pageBackground) = 0;
    virtual bool exportPdf(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        const QString& path,
        const QColor& pageBackground) = 0;
    virtual bool exportMermaidSvg(
        const QString& svg, const QString& path) = 0;
};

class IPlugin
{
public:
    virtual ~IPlugin() = default;
    virtual QString pluginId() const = 0;
    virtual PreviewBackend* createPreview(
        MarkdownRuntime* runtime,
        QWidget* parent,
        QObject* owner) = 0;
    virtual LiveEditorBackend* createLiveEditor(
        QWidget* parent, QObject* owner) = 0;
    virtual ExportBackend* createExporter(
        MarkdownRuntime* runtime,
        QWidget* uiParent,
        QObject* owner) = 0;
};

} // namespace Nebula::WebEngineSuite

#define NebulaWebEngineSuitePlugin_iid \
    "org.nebula.webengine-suite/1.0"

Q_DECLARE_INTERFACE(
    Nebula::WebEngineSuite::IPlugin,
    NebulaWebEngineSuitePlugin_iid)
