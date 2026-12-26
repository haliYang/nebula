#pragma once

#include "../webengine_suite/WebEngineSuiteApi.h"

#include <nebula/markdown/MarkdownRenderer.h>

#include <QColor>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QStringList>
#include <QUrl>

class MarkdownPreviewBridge;
class MarkdownRuntime;
class QTextBrowser;
class QWebEngineView;
class QWidget;
class QEvent;

class WebPreviewController final
    : public QObject
    , public Nebula::WebEngineSuite::PreviewBackend
{
    Q_OBJECT

public:
    WebPreviewController(
        MarkdownRuntime* runtime,
        QWidget* viewParent,
        QObject* parent = nullptr);

    QObject* object() override;
    QWidget* view() const;
    QWidget* devToolsView() const;
    MarkdownPreviewBridge* bridge() const;
    QUrl pdfSource() const override;
    qreal scrollRatio() const override;

    void setBackground(const QColor& color) override;
    void setDocumentCss(const QString& css) override;
    void setScrollRatio(qreal ratio) override;
    void invalidateShell() override;
    void renderMarkdown(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options) override;
    void renderHtmlDocument(
        const QString& html,
        const QUrl& baseUrl) override;
    void renderPdfDocument(const QUrl& source) override;
    void goBack() override;
    bool canGoBack() const override;
    void goForward() override;
    bool canGoForward() const override;
    void reload() override;
    void reloadSource() override;
    void navigateTo(const QUrl& url) override;
    void startFastPreviewFromSource(
        const QString& markdown,
        bool autoAppend,
        const MarkdownRenderer::RenderOptions& options) override;
    void scrollToHeading(int headingIndex) override;
    void showDevTools(bool visible) override;

    bool isFastMode() const override;
    int fastRenderedCount() const override;

signals:
    void ready();
    void urlChanged(const QUrl& url);
    void loadFinished(bool ok);
    void shellLoading();
    void currentHeadingChanged(int headingIndex);
    void scrollRatioChanged(qreal ratio);
    void taskToggleRequested(int taskIndex);
    void mermaidExportRequested(
        const QString& svg, const QString& suggestedName);
    void linkActivated(const QUrl& url);
    void wikiLinkActivated(const QString& target);
    void documentLinkActivated(const QString& target);
    void tableEditorRequested(int tableIndex);
    void textSelectionChanged(
        const QString& text,
        const QPoint& globalPosition);

private:
    void installSelectionEventFilters();
    void syncFixedScrollbarMetrics();
    bool eventFilter(
        QObject* watched, QEvent* event) override;
    void captureTextSelection();
    bool renderHtml(
        const QString& html,
        const QUrl& baseUrl,
        bool forceFastMode = false,
        int* nextHeadingIndex = nullptr);
    void scheduleFastPreviewAppend();
    void appendNextFastPreviewChunk();
    bool updateFastPreviewSections(
        const QStringList& sections,
        const MarkdownRenderer::RenderOptions& options);
    void resetFastState();

    MarkdownRuntime* m_runtime = nullptr;
    QWidget* m_viewParent = nullptr;
    QTextBrowser* m_liteBrowser = nullptr;
    QWebEngineView* m_view = nullptr;
    QWebEngineView* m_devTools = nullptr;
    MarkdownPreviewBridge* m_bridge = nullptr;
    bool m_ready = false;
    bool m_shellDirty = true;
    bool m_fastMode = false;
    QString m_pendingHtml;
    int m_pendingHeading = -1;
    qreal m_scrollRatio = 0.0;

    QStringList m_pendingChunks;
    QStringList m_fastSources;
    quint64 m_fastSerial = 0;
    int m_nextFastHeadingIndex = 0;
    int m_fastRenderedCount = 0;
    bool m_fastComplete = false;
    bool m_fastAppendScheduled = false;
    bool m_fastAutoAppend = false;
    int m_fastAppendBatchRemaining = 0;
    MarkdownRenderer::RenderOptions m_renderOptions;
    QString m_htmlSource;
    QUrl m_htmlSourceBaseUrl;
    QUrl m_pdfSource;
    QString m_documentCss;
    QColor m_background;
};
