#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QUrl>

class MarkdownPreviewBridge;
class MarkdownRuntime;
class QWebEngineView;

class WebPreviewController final : public QObject
{
    Q_OBJECT

public:
    WebPreviewController(
        MarkdownRuntime* runtime,
        QWidget* viewParent,
        QObject* parent = nullptr);

    QWebEngineView* view() const;
    QWebEngineView* devToolsView() const;
    MarkdownPreviewBridge* bridge() const;
    QUrl pdfSource() const;

    void setBackground(const QColor& color);
    void setDocumentCss(const QString& css);
    void setScrollRatio(qreal ratio);
    void invalidateShell();
    void renderMarkdown(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options);
    void renderHtmlDocument(
        const QString& html,
        const QUrl& baseUrl);
    void renderPdfDocument(const QUrl& source);
    void goBack();
    bool canGoBack() const;
    void goForward();
    bool canGoForward() const;
    void reload();
    void reloadSource();
    void navigateTo(const QUrl& url);
    void startFastPreviewFromSource(
        const QString& markdown,
        bool autoAppend,
        const MarkdownRenderer::RenderOptions& options);
    void scrollToHeading(int headingIndex);
    void showDevTools(bool visible);

    bool isFastMode() const;
    int fastRenderedCount() const;

signals:
    void ready();
    void shellLoading();
    void currentHeadingChanged(int headingIndex);
    void taskToggleRequested(int taskIndex);
    void mermaidExportRequested(
        const QString& svg, const QString& suggestedName);
    void linkActivated(const QUrl& url);
    void wikiLinkActivated(const QString& target);
    void documentLinkActivated(const QString& target);

private:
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
};
