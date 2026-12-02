#include "WebPreviewController.h"

#include "PreviewDocumentBuilder.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QScrollBar>
#include <QFrame>
#include <QTextBrowser>
#include <QTextDocument>
#include <QUrl>

WebPreviewController::WebPreviewController(
    MarkdownRuntime* runtime,
    QWidget* viewParent,
    QObject* parent)
    : QObject(parent)
    , m_runtime(runtime)
    , m_viewParent(viewParent)
{
    auto* browser = new QTextBrowser(viewParent);
    browser->setObjectName(QStringLiteral("LitePreviewBrowser"));
    browser->setFrameShape(QFrame::NoFrame);
    browser->setOpenLinks(false);
    browser->setOpenExternalLinks(false);
    m_liteBrowser = browser;
    connect(browser, &QTextBrowser::anchorClicked, this,
            &WebPreviewController::linkActivated);
}

QObject* WebPreviewController::object()
{
    return this;
}

QWidget* WebPreviewController::view() const
{
    return m_liteBrowser;
}

QWidget* WebPreviewController::devToolsView() const
{
    return nullptr;
}

MarkdownPreviewBridge* WebPreviewController::bridge() const
{
    return nullptr;
}

QUrl WebPreviewController::pdfSource() const
{
    return QUrl();
}

qreal WebPreviewController::scrollRatio() const
{
    if (!m_liteBrowser) {
        return 0.0;
    }
    QScrollBar* bar = m_liteBrowser->verticalScrollBar();
    return bar->maximum() > 0
        ? static_cast<qreal>(bar->value()) / bar->maximum()
        : 0.0;
}

void WebPreviewController::setBackground(const QColor& color)
{
    m_background = color;
}

void WebPreviewController::setDocumentCss(const QString& css)
{
    m_documentCss = css;
}

void WebPreviewController::setScrollRatio(qreal ratio)
{
    if (!m_liteBrowser) {
        return;
    }
    QScrollBar* bar = m_liteBrowser->verticalScrollBar();
    bar->setValue(qRound(qBound<qreal>(0.0, ratio, 1.0) * bar->maximum()));
}

void WebPreviewController::invalidateShell()
{
}

void WebPreviewController::renderMarkdown(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options)
{
    if (!m_runtime || !m_liteBrowser) {
        return;
    }
    const QString html =
        m_runtime->renderHtml(markdown, options);
    m_liteBrowser->document()->setBaseUrl(options.baseUrl);
    m_liteBrowser->setHtml(
        PreviewDocumentBuilder::qtDocument(
            PreviewDocumentBuilder::injectHeadingAnchors(html)));
    emit loadFinished(true);
}

void WebPreviewController::renderHtmlDocument(
    const QString& html,
    const QUrl& baseUrl)
{
    if (!m_liteBrowser) {
        return;
    }
    m_htmlSource = html;
    m_htmlSourceBaseUrl = baseUrl;
    m_liteBrowser->document()->setBaseUrl(baseUrl);
    m_liteBrowser->setHtml(html);
    emit urlChanged(baseUrl);
    emit loadFinished(true);
}

void WebPreviewController::renderPdfDocument(const QUrl& source)
{
    m_pdfSource = source;
    renderHtmlDocument(
        tr("<h3>PDF 预览需要完整版 WebEngine。</h3>"
           "<p>当前 lite 构建不会加载 WebEngine。</p>"),
        QUrl());
}

void WebPreviewController::goBack()
{
    if (m_liteBrowser) {
        m_liteBrowser->backward();
    }
}

bool WebPreviewController::canGoBack() const
{
    return m_liteBrowser && m_liteBrowser->isBackwardAvailable();
}

void WebPreviewController::goForward()
{
    if (m_liteBrowser) {
        m_liteBrowser->forward();
    }
}

bool WebPreviewController::canGoForward() const
{
    return m_liteBrowser && m_liteBrowser->isForwardAvailable();
}

void WebPreviewController::reload()
{
    if (m_liteBrowser && !m_htmlSource.isEmpty()) {
        renderHtmlDocument(m_htmlSource, m_htmlSourceBaseUrl);
    }
}

void WebPreviewController::reloadSource()
{
    reload();
}

void WebPreviewController::navigateTo(const QUrl& url)
{
    if (url.isLocalFile() && m_liteBrowser) {
        m_liteBrowser->setSource(url);
        emit urlChanged(url);
        emit loadFinished(true);
    } else {
        emit linkActivated(url);
    }
}

void WebPreviewController::startFastPreviewFromSource(
    const QString& markdown,
    bool,
    const MarkdownRenderer::RenderOptions& options)
{
    renderMarkdown(markdown, options);
}

void WebPreviewController::scrollToHeading(int)
{
}

void WebPreviewController::showDevTools(bool)
{
}

bool WebPreviewController::isFastMode() const
{
    return false;
}

int WebPreviewController::fastRenderedCount() const
{
    return 0;
}

bool WebPreviewController::renderHtml(
    const QString& html,
    const QUrl& baseUrl,
    bool,
    int*)
{
    renderHtmlDocument(html, baseUrl);
    return true;
}

void WebPreviewController::scheduleFastPreviewAppend()
{
}

void WebPreviewController::appendNextFastPreviewChunk()
{
}

bool WebPreviewController::updateFastPreviewSections(
    const QStringList&,
    const MarkdownRenderer::RenderOptions&)
{
    return false;
}

void WebPreviewController::resetFastState()
{
}
