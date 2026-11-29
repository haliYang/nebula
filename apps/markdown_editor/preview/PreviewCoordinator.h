#pragma once

#include <nebula/markdown/MarkdownRenderer.h>

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

class MarkdownRuntime;
class QLabel;
class QQuickWidget;
class QSplitter;
class QStackedWidget;
class QTextBrowser;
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
    QString sansFamily;
    QString monoFamily;
    QString bodySize;
    bool darkTheme = true;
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
        qreal scrollRatio);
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

    bool isFastMode() const;
    int fastRenderedCount() const;

signals:
    void currentHeadingChanged(int headingIndex);
    void taskToggleRequested(int taskIndex);
    void mermaidExportRequested(
        const QString& svg, const QString& suggestedName);
    void qmlResizeRenderRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QWidget* m_root = nullptr;
    QStackedWidget* m_stack = nullptr;
    QTextBrowser* m_textPreview = nullptr;
    QQuickWidget* m_qmlPreview = nullptr;
    QWidget* m_noticePage = nullptr;
    QLabel* m_noticeLabel = nullptr;
    WebPreviewController* m_web = nullptr;
    MarkdownRuntime* m_runtime = nullptr;
    MarkdownRenderer::Backend m_backend =
        MarkdownRenderer::Backend::WebEngine;
    PreviewStyle m_style;
    MarkdownRenderer::RenderOptions m_renderOptions;
    QString m_qmlHtml;
    int m_qmlJumpSerial = 0;
    int m_qmlScrollSerial = 0;
};
