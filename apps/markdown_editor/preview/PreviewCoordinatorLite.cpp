#include "PreviewCoordinator.h"

#include "MarkdownPreviewWidgets.h"
#include "PreviewDocumentBuilder.h"
#include "WebPreviewController.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QDesktopServices>
#include <QLabel>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

PreviewCoordinator::PreviewCoordinator(
    MarkdownRuntime* runtime,
    QObject* qmlContext,
    QWidget* widgetParent,
    QObject* parent)
    : QObject(parent)
    , m_root(new QWidget(widgetParent))
    , m_stack(new QStackedWidget(m_root))
    , m_textPreview(new MarkdownPreviewBrowser(m_stack))
    , m_webHost(new QWidget(m_stack))
    , m_noticePage(new QWidget(m_stack))
    , m_noticeLabel(new QLabel(m_noticePage))
    , m_runtime(runtime)
    , m_qmlContext(qmlContext)
{
    auto* rootLayout = new QVBoxLayout(m_root);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);
    rootLayout->addWidget(m_stack);
    m_stack->setObjectName(QStringLiteral("LitePreviewStack"));
    m_textPreview->setObjectName(QStringLiteral("MarkdownPreview"));
    m_textPreview->setOpenLinks(false);
    m_textPreview->setOpenExternalLinks(false);
    auto* webLayout = new QVBoxLayout(m_webHost);
    webLayout->setContentsMargins(0, 0, 0, 0);
    auto* liteWeb =
        new WebPreviewController(runtime, m_webHost, this);
    m_web = liteWeb;
    webLayout->addWidget(m_web->view());
    auto* noticeLayout = new QVBoxLayout(m_noticePage);
    noticeLayout->setContentsMargins(32, 28, 32, 28);
    m_noticeLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_noticeLabel->setWordWrap(true);
    m_noticeLabel->setTextFormat(Qt::RichText);
    noticeLayout->addWidget(m_noticeLabel);
    noticeLayout->addStretch(1);
    m_stack->addWidget(m_textPreview);
    m_stack->addWidget(m_webHost);
    m_stack->addWidget(m_noticePage);
    m_stack->setCurrentWidget(m_textPreview);
    connect(m_textPreview, &QTextBrowser::anchorClicked,
            this, [this](const QUrl& url) {
                emit linkActivated(url);
            });
    connect(m_textPreview->verticalScrollBar(),
            &QScrollBar::valueChanged, this, [this](int value) {
                QScrollBar* bar =
                    m_textPreview->verticalScrollBar();
                updateScrollRatio(
                    bar->maximum() > 0
                        ? static_cast<qreal>(value) / bar->maximum()
                        : 0.0);
            });
    connect(liteWeb, &WebPreviewController::urlChanged,
            this, &PreviewCoordinator::linkActivated);
    connect(liteWeb, &WebPreviewController::loadFinished,
            this, [this](bool ok) {
                if (ok) {
                    m_stack->setCurrentWidget(m_webHost);
                }
            });
}

QWidget* PreviewCoordinator::widget() const
{
    return m_root;
}

void PreviewCoordinator::setBackend(
    MarkdownRenderer::Backend backend)
{
    if (backend == MarkdownRenderer::Backend::WebEngine
        || backend == MarkdownRenderer::Backend::QmlNative) {
        m_backend = MarkdownRenderer::Backend::Md4c;
    } else {
        m_backend = backend;
    }
}

MarkdownRenderer::Backend PreviewCoordinator::backend() const
{
    return m_backend;
}

qreal PreviewCoordinator::scrollRatio() const
{
    return m_currentScrollRatio;
}

void PreviewCoordinator::renderRichTextFallback(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const PreviewStyle& style,
    qreal scrollRatio)
{
    m_backend = MarkdownRenderer::Backend::Md4c;
    render(markdown, options, style, scrollRatio,
           PreviewContentType::Markdown);
}

void PreviewCoordinator::render(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const PreviewStyle& style,
    qreal scrollRatio,
    PreviewContentType contentType)
{
    m_style = style;
    m_renderOptions = options;
    m_contentType = contentType;
    if (contentType == PreviewContentType::Html) {
        m_web->renderHtmlDocument(markdown, options.baseUrl);
        m_stack->setCurrentWidget(m_webHost);
        return;
    }
    if (contentType == PreviewContentType::Text) {
        m_textPreview->setPlainText(markdown);
        m_stack->setCurrentWidget(m_textPreview);
        setScrollRatio(scrollRatio);
        return;
    }
    if (contentType == PreviewContentType::StructuredSource) {
        m_web->renderHtmlDocument(markdown, QUrl());
        m_stack->setCurrentWidget(m_webHost);
        return;
    }
    if (contentType == PreviewContentType::Pdf
        || contentType == PreviewContentType::Image
        || contentType == PreviewContentType::Video) {
        showNotice(tr("<h3>该文档类型需要完整版预览组件。</h3>"));
        return;
    }
    m_backend = MarkdownRenderer::Backend::Md4c;
    m_textPreview->document()->setBaseUrl(options.baseUrl);
    const QString html = m_runtime->renderHtml(markdown, options);
    m_textPreview->setHtml(
        PreviewDocumentBuilder::qtDocument(
            PreviewDocumentBuilder::injectHeadingAnchors(html)));
    m_stack->setCurrentWidget(m_textPreview);
    setScrollRatio(scrollRatio);
}

void PreviewCoordinator::renderPdf(
    const QUrl&, const PreviewStyle& style)
{
    m_style = style;
    m_contentType = PreviewContentType::Pdf;
    showNotice(tr("<h3>PDF 预览需要完整版 WebEngine。</h3>"));
}

void PreviewCoordinator::renderImage(
    const QUrl& source,
    const QString&,
    const PreviewStyle& style)
{
    m_style = style;
    m_contentType = PreviewContentType::Image;
    showNotice(
        QStringLiteral("<img src=\"%1\" style=\"max-width:100%;\">")
            .arg(source.toString()));
}

void PreviewCoordinator::renderVideo(
    const QUrl&, const QString&, const PreviewStyle& style)
{
    m_style = style;
    m_contentType = PreviewContentType::Video;
    showNotice(tr("<h3>视频预览需要完整版 Qt Multimedia/QML。</h3>"));
}

void PreviewCoordinator::renderStructuredSource(
    const QString& source,
    const QString& language,
    const QString& diagnostic,
    bool valid,
    const PreviewStyle& style)
{
    m_style = style;
    m_contentType = PreviewContentType::StructuredSource;
    m_web->renderHtmlDocument(
        PreviewDocumentBuilder::structuredSourceDocument(
            source, language, diagnostic, valid),
        QUrl());
    m_stack->setCurrentWidget(m_webHost);
}

void PreviewCoordinator::pauseVideo()
{
}

void PreviewCoordinator::startFastPreviewFromSource(
    const QString&,
    bool,
    const MarkdownRenderer::RenderOptions&)
{
}

void PreviewCoordinator::setScrollRatio(qreal ratio)
{
    m_currentScrollRatio = qBound<qreal>(0.0, ratio, 1.0);
    if (m_stack->currentWidget() == m_textPreview) {
        QScrollBar* bar = m_textPreview->verticalScrollBar();
        bar->setValue(qRound(m_currentScrollRatio * bar->maximum()));
    } else if (m_stack->currentWidget() == m_webHost) {
        m_web->setScrollRatio(m_currentScrollRatio);
    }
}

void PreviewCoordinator::scrollToSourceLine(
    int line, int lineCount)
{
    if (line <= 0 || lineCount <= 0) {
        return;
    }
    const qreal ratio = lineCount > 1
        ? static_cast<qreal>(line - 1)
            / static_cast<qreal>(lineCount - 1)
        : 0.0;
    QTimer::singleShot(0, this, [this, ratio] {
        setScrollRatio(ratio);
    });
}

void PreviewCoordinator::updateScrollRatio(qreal ratio)
{
    const qreal clamped = qBound<qreal>(0.0, ratio, 1.0);
    if (qFuzzyCompare(m_currentScrollRatio + 1.0, clamped + 1.0)) {
        return;
    }
    m_currentScrollRatio = clamped;
    emit scrollRatioChanged(clamped);
}

void PreviewCoordinator::scrollToHeading(
    int headingIndex,
    const QString&,
    const QStringList&)
{
    m_textPreview->scrollToAnchor(
        QStringLiteral("md-heading-%1").arg(headingIndex));
}

void PreviewCoordinator::applyStyle(const PreviewStyle& style)
{
    m_style = style;
    m_textPreview->document()->setDefaultStyleSheet(
        QStringLiteral(
            "body{color:%1;background:%2;font-family:'%3';}"
            "pre{background:%4;color:%5;}")
            .arg(
                style.text.name(),
                style.background.name(),
                style.sansFamily,
                style.codeSurface.name(),
                style.codeText.name()));
    m_web->setBackground(style.background);
}

void PreviewCoordinator::showNotice(const QString& html)
{
    m_noticeLabel->setText(html);
    m_stack->setCurrentWidget(m_noticePage);
}

void PreviewCoordinator::openInternalAnchor(const QString& fragment)
{
    m_textPreview->scrollToAnchor(fragment);
}

void PreviewCoordinator::showDevTools(bool)
{
}

void PreviewCoordinator::goBack()
{
    m_web->goBack();
}

bool PreviewCoordinator::canGoBack() const
{
    return m_web->canGoBack();
}

void PreviewCoordinator::goForward()
{
    m_web->goForward();
}

bool PreviewCoordinator::canGoForward() const
{
    return m_web->canGoForward();
}

void PreviewCoordinator::reload()
{
    m_web->reload();
}

void PreviewCoordinator::handleQmlScrollRatio(qreal ratio)
{
    updateScrollRatio(ratio);
}

void PreviewCoordinator::handleWebReady()
{
}

void PreviewCoordinator::handleWebUrlChanged(const QUrl&)
{
}

void PreviewCoordinator::handleWebLoadFinished(bool)
{
}

void PreviewCoordinator::handleWebShellLoading()
{
}

void PreviewCoordinator::handleWebScrollRatio(qreal ratio)
{
    updateScrollRatio(ratio);
}

void PreviewCoordinator::handleWebCurrentHeading(int headingIndex)
{
    emit currentHeadingChanged(headingIndex);
}

void PreviewCoordinator::handleWebTaskToggle(int taskIndex)
{
    emit taskToggleRequested(taskIndex);
}

void PreviewCoordinator::handleWebMermaidExport(
    const QString& svg, const QString& suggestedName)
{
    emit mermaidExportRequested(svg, suggestedName);
}

void PreviewCoordinator::handleWebLink(const QUrl& url)
{
    emit linkActivated(url);
}

void PreviewCoordinator::handleWebWikiLink(const QString& target)
{
    emit wikiLinkActivated(target);
}

void PreviewCoordinator::handleWebDocumentLink(const QString& target)
{
    emit documentLinkActivated(target);
}

void PreviewCoordinator::setVideoFullscreen(bool)
{
}

void PreviewCoordinator::ensureQmlPreview()
{
}

void PreviewCoordinator::ensureImageViewer()
{
}

void PreviewCoordinator::ensureVideoViewer()
{
}

void PreviewCoordinator::detachQmlPreview()
{
}

void PreviewCoordinator::applyImageViewerStyle(const PreviewStyle&)
{
}

void PreviewCoordinator::applyVideoViewerStyle(const PreviewStyle&)
{
}

void PreviewCoordinator::navigateAddress()
{
}

void PreviewCoordinator::syncBrowserControls()
{
}

bool PreviewCoordinator::isFastMode() const
{
    return false;
}

int PreviewCoordinator::fastRenderedCount() const
{
    return 0;
}
