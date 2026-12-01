#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QColor>
#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>

class MarkdownRuntime;
class QLabel;
class QLineEdit;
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

struct PreviewStyle {
    QColor surface;
    QColor background;
    QColor backgroundBase;
    QImage backgroundImage;
    QString backgroundImageSource;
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
    void taskToggleRequested(int taskIndex);
    void mermaidExportRequested(
        const QString& svg, const QString& suggestedName);
    void linkActivated(const QUrl& url);
    void wikiLinkActivated(const QString& target);
    void documentLinkActivated(const QString& target);
private:
    void ensureQmlPreview();
    void detachQmlPreview();
    void applyImageViewerStyle(const PreviewStyle& style);
    void applyVideoViewerStyle(const PreviewStyle& style);
    void navigateAddress();
    void syncBrowserControls();
private slots:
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
    QToolButton* m_sourceButton = nullptr;
    QWidget* m_qmlHost = nullptr;
    QQuickWidget* m_qmlPreview = nullptr;
    QQuickWidget* m_imagePreview = nullptr;
    QQuickView* m_videoView = nullptr;
    QWidget* m_videoHost = nullptr;
    QWidget* m_noticePage = nullptr;
    QLabel* m_noticeLabel = nullptr;
    WebPreviewController* m_web = nullptr;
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
    bool m_videoWindowWasMaximized = false;
};
