#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QColor>
#include <QImage>
#include <QObject>
#include <QPoint>
#include <QString>
#include <QStringList>

class MarkdownRuntime;
class QLabel;
class QEvent;
class QLineEdit;
class QVBoxLayout;
class QQuickView;
class QQuickWidget;
class QSplitter;
class QStackedWidget;
class QTextBrowser;
class QToolButton;
class QUrl;
class QWidget;
class WebPreviewController;
class PreviewBackgroundImageProvider;

namespace Nebula::WebEngineSuite {
class PreviewBackend;
}

struct PreviewStyle {
    QColor surface;
    QColor background;
    QColor backgroundBase;
    QImage backgroundImage;
    QString backgroundImageSource;
    QString backgroundImagePath;
    qreal backgroundImageOpacity = 1.0;
    QColor text;
    QColor muted;
    QColor accent;
    QColor selection;
    QColor codeSurface;
    QColor codeText;
    QColor border;
    QColor success;
    QColor error;
    QString sansFamily;
    QString monoFamily;
    QString bodySize;
    int bodyPixelSize = 14;
    int codePixelSize = 13;
    bool darkTheme = true;
};

enum class PreviewContentType {
    Markdown,
    Html,
    Pdf,
    Image,
    Video,
    StructuredSource,
    Text
};

class PreviewCoordinator final : public QObject
{
    Q_OBJECT

public:
    PreviewCoordinator(
        MarkdownRuntime* runtime,
        QObject* qmlContext,
        QWidget* widgetParent,
        QObject* parent = nullptr);

    QWidget* widget() const;
    void setBackend(MarkdownRenderer::Backend backend);
    MarkdownRenderer::Backend backend() const;
    qreal scrollRatio() const;
    void renderRichTextFallback(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        const PreviewStyle& style,
        qreal scrollRatio);

    void render(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options,
        const PreviewStyle& style,
        qreal scrollRatio,
        PreviewContentType contentType =
            PreviewContentType::Markdown);
    void renderPdf(
        const QUrl& source,
        const PreviewStyle& style);
    void renderImage(
        const QUrl& source,
        const QString& fileName,
        const PreviewStyle& style);
    void renderVideo(
        const QUrl& source,
        const QString& fileName,
        const PreviewStyle& style);
    void renderStructuredSource(
        const QString& source,
        const QString& language,
        const QString& diagnostic,
        bool valid,
        const PreviewStyle& style);
    void pauseVideo();
    void startFastPreviewFromSource(
        const QString& markdown,
        bool autoAppend,
        const MarkdownRenderer::RenderOptions& options);
    void setScrollRatio(qreal ratio);
    void scrollToSourceLine(int line, int lineCount);
    void scrollToHeading(
        int headingIndex,
        const QString& title,
        const QStringList& allHeadings);
    void applyStyle(const PreviewStyle& style);
    void showNotice(const QString& html);
    void openInternalAnchor(const QString& fragment);
    void showDevTools(bool visible);
    void goBack();
    bool canGoBack() const;
    void goForward();
    bool canGoForward() const;
    void reload();

    bool isFastMode() const;
    int fastRenderedCount() const;

signals:
    void currentHeadingChanged(int headingIndex);
    void scrollRatioChanged(qreal ratio);
    void taskToggleRequested(int taskIndex);
    void mermaidExportRequested(
        const QString& svg, const QString& suggestedName);
    void textSelectionChanged(
        const QString& text,
        const QPoint& globalPosition);
    void linkActivated(const QUrl& url);
    void wikiLinkActivated(const QString& target);
    void documentLinkActivated(const QString& target);
    void tableEditorRequested(int tableIndex);
private:
    bool eventFilter(
        QObject* watched, QEvent* event) override;
    void emitTextPreviewSelection();
    bool ensureWebPreview();
    void updateScrollRatio(qreal ratio);
    void connectWebPreview();
    void ensureQmlPreview();
    void applyQmlZoom();
    void ensureImageViewer();
    void ensureVideoViewer();
    void detachQmlPreview();
    void applyImageViewerStyle(const PreviewStyle& style);
    void applyVideoViewerStyle(const PreviewStyle& style);
    void navigateAddress();
    void syncBrowserControls();
private slots:
    void handleQmlScrollRatio(qreal ratio);
    void handleWebReady();
    void handleWebUrlChanged(const QUrl& url);
    void handleWebLoadFinished(bool ok);
    void handleWebShellLoading();
    void handleWebScrollRatio(qreal ratio);
    void handleWebCurrentHeading(int headingIndex);
    void handleWebTaskToggle(int taskIndex);
    void handleWebMermaidExport(
        const QString& svg, const QString& suggestedName);
    void handleWebLink(const QUrl& url);
    void handleWebWikiLink(const QString& target);
    void handleWebDocumentLink(const QString& target);
    void setVideoFullscreen(bool fullscreen);

private:
    QWidget* m_root = nullptr;
    QStackedWidget* m_stack = nullptr;
    QTextBrowser* m_textPreview = nullptr;
    QWidget* m_webHost = nullptr;
    QWidget* m_browserBar = nullptr;
    QLineEdit* m_addressEdit = nullptr;
    QToolButton* m_backButton = nullptr;
    QToolButton* m_forwardButton = nullptr;
    QToolButton* m_reloadButton = nullptr;
    QToolButton* m_sourceButton = nullptr;
    QVBoxLayout* m_webLayout = nullptr;
    QWidget* m_qmlHost = nullptr;
    QQuickWidget* m_qmlPreview = nullptr;
    QQuickWidget* m_imagePreview = nullptr;
    QQuickView* m_videoView = nullptr;
    QWidget* m_videoHost = nullptr;
    QWidget* m_noticePage = nullptr;
    QLabel* m_noticeLabel = nullptr;
    Nebula::WebEngineSuite::PreviewBackend* m_web = nullptr;
    MarkdownRuntime* m_runtime = nullptr;
    PreviewBackgroundImageProvider* m_backgroundProvider = nullptr;
    QObject* m_qmlContext = nullptr;
    MarkdownRenderer::Backend m_backend =
        MarkdownRenderer::Backend::WebEngine;
    PreviewStyle m_style;
    MarkdownRenderer::RenderOptions m_renderOptions;
    PreviewContentType m_contentType =
        PreviewContentType::Markdown;
    int m_qmlScrollSerial = 0;
    int m_qmlZoomPercent = 100;
    int m_qmlZoomWheelRemainder = 0;
    qreal m_currentScrollRatio = 0.0;
    bool m_qmlScrollConnected = false;
    QMetaObject::Connection m_qmlScrollConnection;
    bool m_videoWindowWasMaximized = false;
    bool m_webFallbackActive = false;
};
