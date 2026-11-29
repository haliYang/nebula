#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

class MarkdownRuntime;
class QLabel;
class QLineEdit;
class QQuickWidget;
class QSplitter;
class QStackedWidget;
class QTextBrowser;
class QToolButton;
class QUrl;
class QWidget;
class WebPreviewController;

struct PreviewStyle {
    QColor surface;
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
private:
    void ensureQmlPreview();
    void detachQmlPreview();
    void navigateAddress();
    void syncBrowserControls();

    QWidget* m_root = nullptr;
    QStackedWidget* m_stack = nullptr;
    QTextBrowser* m_textPreview = nullptr;
    QWidget* m_webHost = nullptr;
    QWidget* m_browserBar = nullptr;
    QLineEdit* m_addressEdit = nullptr;
    QToolButton* m_backButton = nullptr;
    QToolButton* m_forwardButton = nullptr;
    QWidget* m_qmlHost = nullptr;
    QQuickWidget* m_qmlPreview = nullptr;
    QWidget* m_noticePage = nullptr;
    QLabel* m_noticeLabel = nullptr;
    WebPreviewController* m_web = nullptr;
    MarkdownRuntime* m_runtime = nullptr;
    QObject* m_qmlContext = nullptr;
    MarkdownRenderer::Backend m_backend =
        MarkdownRenderer::Backend::WebEngine;
    PreviewStyle m_style;
    MarkdownRenderer::RenderOptions m_renderOptions;
    PreviewContentType m_contentType =
        PreviewContentType::Markdown;
    int m_qmlScrollSerial = 0;
};
