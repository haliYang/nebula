#include "WebPreviewController.h"

#include "MarkdownPreviewBridge.h"
#include "PreviewDocumentBuilder.h"
#include "SafeMarkdownWebPage.h"
#include "../document/DocumentLimits.h"
#include "../ui/ContentZoom.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QFileInfo>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QMouseEvent>
#include <QVariantMap>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineHistory>
#include <QWebEngineSettings>
#include <QWebEngineView>

namespace {
bool isAtxHeading(const QString& line)
{
    int index = 0;
    while (index < line.size() && index < 3
           && line.at(index) == QLatin1Char(' ')) {
        ++index;
    }
    if (index >= line.size() || line.at(index) != QLatin1Char('#')) {
        return false;
    }
    int markers = 0;
    while (index < line.size() && line.at(index) == QLatin1Char('#')) {
        ++index;
        ++markers;
    }
    return markers >= 1 && markers <= 6
        && index < line.size()
        && line.at(index).isSpace();
}

QStringList splitMarkdown(
    const QString& markdown, int targetCharacters)
{
    QStringList chunks;
    QString current;
    current.reserve(qMax(targetCharacters * 2, 4096));
    int lineStart = 0;
    bool insideFence = false;
    QChar fenceCharacter;
    while (lineStart < markdown.size()) {
        int lineEnd = markdown.indexOf(QLatin1Char('\n'), lineStart);
        const bool hasNewline = lineEnd >= 0;
        if (!hasNewline) {
            lineEnd = markdown.size();
        }
        const QString line =
            markdown.mid(lineStart, lineEnd - lineStart);
        const QString trimmed = line.trimmed();
        const bool fenceLine =
            trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~"));
        if (!insideFence && current.size() >= targetCharacters
            && isAtxHeading(line)) {
            chunks.append(current);
            current.clear();
        }
        current += line;
        if (hasNewline) {
            current += QLatin1Char('\n');
        }
        if (fenceLine) {
            const QChar marker = trimmed.at(0);
            if (!insideFence) {
                insideFence = true;
                fenceCharacter = marker;
            } else if (marker == fenceCharacter) {
                insideFence = false;
            }
        }
        lineStart = lineEnd + (hasNewline ? 1 : 0);
    }
    if (!current.isEmpty()) {
        chunks.append(current);
    }
    return chunks;
}

QString sectionHtml(const QString& html, int index)
{
    return QStringLiteral(
        "<section class=\"nebula-preview-section\" "
        "data-nebula-section-index=\"%1\">%2</section>")
        .arg(index)
        .arg(html);
}
} // namespace

WebPreviewController::WebPreviewController(
    MarkdownRuntime* runtime,
    QWidget* viewParent,
    QObject* parent)
    : QObject(parent)
    , m_runtime(runtime)
    , m_viewParent(viewParent)
    , m_view(new QWebEngineView(viewParent))
    , m_bridge(new MarkdownPreviewBridge(this))
{
    m_view->setObjectName(QStringLiteral("WebMarkdownPreview"));
    m_view->setPage(new SafeMarkdownWebPage(m_view));
    m_view->setZoomFactor(
        ContentZoom::kDefaultFactor);
    connect(
        static_cast<SafeMarkdownWebPage*>(m_view->page()),
        &SafeMarkdownWebPage::linkActivated,
        this, &WebPreviewController::linkActivated);
    m_view->setAttribute(Qt::WA_TranslucentBackground);
    m_view->setAutoFillBackground(false);
    m_view->page()->setBackgroundColor(Qt::transparent);
    m_view->setContextMenuPolicy(Qt::NoContextMenu);
    installSelectionEventFilters();

    auto* channel = new QWebChannel(m_view->page());
    channel->registerObject(
        QStringLiteral("nebulaPreview"), m_bridge);
    m_view->page()->setWebChannel(channel);
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::PluginsEnabled, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::JavascriptEnabled, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::JavascriptCanOpenWindows, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::PdfViewerEnabled, true);

    connect(m_bridge, &MarkdownPreviewBridge::currentHeadingChanged,
            this, &WebPreviewController::currentHeadingChanged);
    connect(m_bridge, &MarkdownPreviewBridge::scrollRatioChanged,
            this, &WebPreviewController::scrollRatioChanged);
    connect(m_bridge, &MarkdownPreviewBridge::taskToggleRequested,
            this, &WebPreviewController::taskToggleRequested);
    connect(m_bridge, &MarkdownPreviewBridge::mermaidExportRequested,
            this, &WebPreviewController::mermaidExportRequested);
    connect(m_bridge, &MarkdownPreviewBridge::wikiLinkActivated,
            this, &WebPreviewController::wikiLinkActivated);
    connect(m_bridge, &MarkdownPreviewBridge::documentLinkActivated,
            this, &WebPreviewController::documentLinkActivated);
    connect(m_bridge, &MarkdownPreviewBridge::tableEditorRequested,
            this, &WebPreviewController::tableEditorRequested);
    connect(m_bridge,
            &MarkdownPreviewBridge::morePreviewContentRequested,
            this, [this] {
                m_fastAppendBatchRemaining =
                    qMax(m_fastAppendBatchRemaining, 4);
                scheduleFastPreviewAppend();
            });
    connect(m_view, &QWebEngineView::loadFinished, this,
            [this](bool ok) {
                emit loadFinished(ok);
                m_ready = ok;
                if (!ok) {
                    return;
                }
                installSelectionEventFilters();
                syncFixedScrollbarMetrics();
                if (!m_pendingHtml.isEmpty()) {
                    const QString pending = m_pendingHtml;
                    m_pendingHtml.clear();
                    renderHtml(pending, QUrl(), m_fastMode);
                }
                emit ready();
                if (m_pendingHeading >= 0) {
                    scrollToHeading(m_pendingHeading);
                } else {
                    setScrollRatio(m_scrollRatio);
                }
            });
    connect(m_view, &QWebEngineView::urlChanged,
            this, &WebPreviewController::urlChanged);
}

void WebPreviewController::installSelectionEventFilters()
{
    if (!m_view) {
        return;
    }
    m_view->installEventFilter(this);
    const auto children = m_view->findChildren<QWidget*>();
    for (QWidget* child : children) {
        child->installEventFilter(this);
    }
}

void WebPreviewController::syncFixedScrollbarMetrics()
{
    if (!m_view || !m_view->page()) {
        return;
    }
    m_view->page()->runJavaScript(
        ContentZoom::fixedWebScrollbarScript(
            m_view->zoomFactor()));
}

bool WebPreviewController::eventFilter(
    QObject* watched, QEvent* event)
{
    auto* watchedWidget =
        qobject_cast<QWidget*>(watched);
    const bool previewWidget =
        watchedWidget
        && (watchedWidget == m_view
            || m_view->isAncestorOf(watchedWidget));
    if (event->type() == QEvent::MouseButtonRelease
        && previewWidget) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            QTimer::singleShot(
                0, this,
                &WebPreviewController::captureTextSelection);
        }
    }
    return QObject::eventFilter(watched, event);
}

void WebPreviewController::captureTextSelection()
{
    if (!m_ready || !m_view->page()) {
        return;
    }
    m_view->page()->runJavaScript(
        QStringLiteral(
            "(()=>{const selection=window.getSelection();"
            "if(!selection||selection.rangeCount===0||"
            "selection.isCollapsed){return {text:'',x:0,y:0};}"
            "const range=selection.getRangeAt(0);"
            "const rect=range.getBoundingClientRect();"
            "return {text:selection.toString(),"
            "x:rect.right,y:rect.bottom};})()"),
        [this](const QVariant& value) {
            const QVariantMap selection =
                value.toMap();
            const QString text =
                selection.value(
                    QStringLiteral("text")).toString().trimmed();
            if (text.isEmpty()) {
                emit textSelectionChanged(
                    QString(), QPoint());
                return;
            }
            const qreal zoom = m_view->zoomFactor();
            const QPoint local(
                qRound(
                    selection.value(
                        QStringLiteral("x")).toDouble()
                    * zoom),
                qRound(
                    selection.value(
                        QStringLiteral("y")).toDouble()
                    * zoom));
            emit textSelectionChanged(
                text, m_view->mapToGlobal(local));
        });
}

QObject* WebPreviewController::object()
{
    return this;
}

QWidget* WebPreviewController::view() const
{
    return m_view;
}

QWidget* WebPreviewController::devToolsView() const
{
    return m_devTools;
}

MarkdownPreviewBridge* WebPreviewController::bridge() const
{
    return m_bridge;
}

QUrl WebPreviewController::pdfSource() const
{
    return m_pdfSource;
}

qreal WebPreviewController::scrollRatio() const
{
    return m_scrollRatio;
}

void WebPreviewController::setBackground(const QColor& color)
{
    m_view->page()->setBackgroundColor(color);
    invalidateShell();
}

void WebPreviewController::setDocumentCss(const QString& css)
{
    if (m_documentCss == css) {
        return;
    }
    m_documentCss = css;
    invalidateShell();
}

void WebPreviewController::setScrollRatio(qreal ratio)
{
    m_scrollRatio = qBound<qreal>(0.0, ratio, 1.0);
    if (!m_ready || !m_view->page()) {
        return;
    }
    const QString script = QStringLiteral(
        "(function(){"
        "var html=document.documentElement;"
        "var body=document.body;"
        "var height=Math.max(html?html.scrollHeight:0,"
        "body?body.scrollHeight:0);"
        "var maximum=Math.max(0,height-window.innerHeight);"
        "window.scrollTo(0,Math.round(maximum*%1));"
        "})();")
        .arg(QString::number(m_scrollRatio, 'f', 6));
    m_view->page()->runJavaScript(script);
}

void WebPreviewController::invalidateShell()
{
    m_shellDirty = true;
}

void WebPreviewController::renderMarkdown(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options)
{
    m_pdfSource.clear();
    if (auto* page = dynamic_cast<SafeMarkdownWebPage*>(
            m_view->page())) {
        page->setNavigationMode(
            PreviewNavigationMode::Markdown);
        page->setAllowedRoot(QUrl());
    }
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::PluginsEnabled, false);
    m_renderOptions = options;
    if (markdown.size() <= DocumentLimits::FastPreviewCharacters) {
        resetFastState();
        renderHtml(
            m_runtime->renderHtml(markdown, options),
            options.baseUrl);
        return;
    }

    m_fastAutoAppend =
        markdown.size() <= DocumentLimits::AutomaticPreviewCharacters;
    m_fastAppendBatchRemaining = 0;
    QStringList chunks =
        splitMarkdown(
            markdown, DocumentLimits::InitialLoadChunkCharacters);
    if (chunks.isEmpty()) {
        return;
    }
    if (updateFastPreviewSections(chunks, options)) {
        return;
    }

    ++m_fastSerial;
    m_fastAppendScheduled = false;
    m_pendingChunks.clear();
    const QString firstChunk = chunks.takeFirst();
    m_fastSources = QStringList{firstChunk} + chunks;
    m_pendingChunks = chunks;
    m_nextFastHeadingIndex = 0;
    m_fastRenderedCount = 1;
    m_fastComplete = chunks.isEmpty();
    const QString html = sectionHtml(
        m_runtime->renderHtml(firstChunk, options), 0);
    renderHtml(
        html, options.baseUrl, true,
        &m_nextFastHeadingIndex);
}

void WebPreviewController::renderHtmlDocument(
    const QString& html,
    const QUrl& baseUrl)
{
    m_pdfSource.clear();
    m_htmlSource = html;
    m_htmlSourceBaseUrl = baseUrl;
    if (auto* page = dynamic_cast<SafeMarkdownWebPage*>(
            m_view->page())) {
        page->setNavigationMode(
            PreviewNavigationMode::HtmlDocument);
        page->setAllowedRoot(baseUrl);
    }
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::PluginsEnabled, false);
    resetFastState();
    m_pendingHtml.clear();
    m_pendingHeading = -1;
    m_ready = false;
    m_shellDirty = true;
    m_fastMode = false;
    emit shellLoading();
    m_view->setHtml(html, baseUrl);
}

void WebPreviewController::renderPdfDocument(const QUrl& source)
{
    if (!source.isValid() || source.isEmpty()) {
        return;
    }
    if (auto* page = dynamic_cast<SafeMarkdownWebPage*>(
            m_view->page())) {
        page->setNavigationMode(
            PreviewNavigationMode::PdfDocument);
        page->setAllowedRoot(source.isLocalFile()
            ? QUrl::fromLocalFile(
                  QFileInfo(source.toLocalFile()).absolutePath())
            : QUrl());
    }
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::PdfViewerEnabled, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::PluginsEnabled, true);
    resetFastState();
    m_pendingHtml.clear();
    m_pendingHeading = -1;
    m_htmlSource.clear();
    m_htmlSourceBaseUrl.clear();
    m_pdfSource = source;
    m_ready = false;
    m_shellDirty = false;
    m_fastMode = false;
    m_view->setUrl(source);
}

void WebPreviewController::goBack()
{
    if (m_view->history()->canGoBack()) {
        m_view->back();
    }
}

bool WebPreviewController::canGoBack() const
{
    return m_view->history()->canGoBack();
}

void WebPreviewController::goForward()
{
    if (m_view->history()->canGoForward()) {
        m_view->forward();
    }
}

bool WebPreviewController::canGoForward() const
{
    return m_view->history()->canGoForward();
}

void WebPreviewController::reload()
{
    m_view->reload();
}

void WebPreviewController::reloadSource()
{
    if (!m_pdfSource.isEmpty()) {
        renderPdfDocument(m_pdfSource);
        return;
    }
    if (!m_htmlSource.isEmpty()) {
        renderHtmlDocument(m_htmlSource, m_htmlSourceBaseUrl);
    }
}

void WebPreviewController::navigateTo(const QUrl& url)
{
    if (!url.isValid() || url.isEmpty()) {
        return;
    }
    if (auto* page = dynamic_cast<SafeMarkdownWebPage*>(
            m_view->page())) {
        if (!m_pdfSource.isEmpty()) {
            page->setNavigationMode(
                PreviewNavigationMode::PdfDocument);
            page->setAllowedRoot(m_pdfSource.isLocalFile()
                ? QUrl::fromLocalFile(
                      QFileInfo(m_pdfSource.toLocalFile())
                          .absolutePath())
                : QUrl());
        } else {
            page->setNavigationMode(
                PreviewNavigationMode::HtmlDocument);
            page->setAllowedRoot(m_htmlSourceBaseUrl);
        }
    }
    m_view->setUrl(url);
}

void WebPreviewController::startFastPreviewFromSource(
    const QString& markdown,
    bool autoAppend,
    const MarkdownRenderer::RenderOptions& options)
{
    if (markdown.size() <= DocumentLimits::FastPreviewCharacters) {
        return;
    }
    QStringList chunks =
        splitMarkdown(
            markdown, DocumentLimits::InitialLoadChunkCharacters);
    if (chunks.isEmpty()) {
        return;
    }
    m_renderOptions = options;
    ++m_fastSerial;
    m_fastAppendScheduled = false;
    const QString firstChunk = chunks.takeFirst();
    m_pendingChunks = chunks;
    m_fastSources = QStringList{firstChunk} + chunks;
    m_nextFastHeadingIndex = 0;
    m_fastRenderedCount = 1;
    m_fastComplete = chunks.isEmpty();
    m_fastAutoAppend = autoAppend;
    m_fastAppendBatchRemaining = 0;
    renderHtml(
        sectionHtml(
            m_runtime->renderHtml(firstChunk, options), 0),
        options.baseUrl, true, &m_nextFastHeadingIndex);
}

void WebPreviewController::scrollToHeading(int headingIndex)
{
    m_pendingHeading = headingIndex;
    if (!m_ready || !m_view->page()) {
        return;
    }
    const QString anchor =
        QStringLiteral("md-heading-%1").arg(headingIndex);
    QPointer<WebPreviewController> guard(this);
    m_view->page()->runJavaScript(
        QStringLiteral(
            "var h=document.getElementById('%1');"
            "if(h){h.scrollIntoView({block:'start',behavior:'auto'});"
            "true}else{false}")
            .arg(anchor),
        [guard, headingIndex](const QVariant& found) {
            if (!guard) {
                return;
            }
            if (found.toBool()
                && guard->m_pendingHeading == headingIndex) {
                guard->m_pendingHeading = -1;
            } else if (!found.toBool()
                       && !guard->m_pendingChunks.isEmpty()) {
                guard->m_fastAppendBatchRemaining =
                    qMax(
                        guard->m_fastAppendBatchRemaining,
                        guard->m_pendingChunks.size());
                guard->scheduleFastPreviewAppend();
            }
        });
}

void WebPreviewController::showDevTools(bool visible)
{
    if (!m_view || !m_view->page()) {
        return;
    }
    if (visible) {
        if (!m_devTools) {
            m_devTools = new QWebEngineView(m_viewParent);
            m_devTools->setObjectName(
                QStringLiteral("WebEngineDevTools"));
            m_devTools->setWindowTitle(
                tr("WebEngine 开发者工具"));
        }
        if (m_view->page()->devToolsPage()
            != m_devTools->page()) {
            m_view->page()->setDevToolsPage(
                m_devTools->page());
        }
        m_devTools->show();
        return;
    }
    if (m_devTools) {
        m_devTools->hide();
    }
    // Detaching the inspector disables Chromium overlay HUDs such as
    // the viewport-size badge that otherwise survives after the
    // developer tools panel is hidden.
    m_view->page()->setDevToolsPage(nullptr);
}

bool WebPreviewController::isFastMode() const
{
    return m_fastMode;
}

int WebPreviewController::fastRenderedCount() const
{
    return m_fastRenderedCount;
}

bool WebPreviewController::renderHtml(
    const QString& html,
    const QUrl& baseUrl,
    bool forceFastMode,
    int* nextHeadingIndex)
{
    const bool fastMode =
        forceFastMode
        || html.size() > DocumentLimits::FastPreviewCharacters;
    const QString anchored = fastMode
        ? html
        : PreviewDocumentBuilder::injectHeadingAnchors(
              html, nextHeadingIndex);
    if (!m_ready || m_shellDirty || fastMode != m_fastMode) {
        m_ready = false;
        m_shellDirty = false;
        m_fastMode = fastMode;
        if (fastMode) {
            m_pendingHtml = anchored;
        } else {
            m_pendingHtml.clear();
        }
        emit shellLoading();
        QString document = fastMode
            ? PreviewDocumentBuilder::fastWebDocument(
                  QString(), false)
            : PreviewDocumentBuilder::webDocument(
                  anchored, false);
        if (!m_documentCss.trimmed().isEmpty()) {
            document.replace(
                QStringLiteral("</head>"),
                QStringLiteral("<style>%1</style></head>")
                    .arg(m_documentCss));
        }
        m_view->setHtml(document, baseUrl);
        return true;
    }

    QJsonArray payload;
    payload.append(anchored);
    const QString htmlJson = QString::fromUtf8(
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    const QString script = QStringLiteral(
        "(function(){"
        "try{"
        "var html=%1[0];"
        "if(!window.nebulaReplaceMarkdownContent)return false;"
        "window.nebulaReplaceMarkdownContent(html,%2);"
        "return true;"
        "}catch(error){"
        "console.error('Nebula preview update:',error);"
        "return false;"
        "}"
        "})();")
        .arg(htmlJson, QString::number(m_scrollRatio, 'f', 6));

    QPointer<WebPreviewController> guard(this);
    m_view->page()->runJavaScript(
        script,
        [guard](const QVariant& accepted) {
            if (!guard) {
                return;
            }
            if (!accepted.toBool()) {
                guard->m_ready = false;
                guard->m_shellDirty = true;
            } else if (
                guard->m_fastAutoAppend
                && !guard->m_pendingChunks.isEmpty()) {
                guard->scheduleFastPreviewAppend();
            }
        });
    return false;
}

void WebPreviewController::scheduleFastPreviewAppend()
{
    if (m_pendingChunks.isEmpty() || m_fastAppendScheduled) {
        return;
    }
    m_fastAppendScheduled = true;
    const quint64 serial = m_fastSerial;
    QTimer::singleShot(16, this, [this, serial] {
        if (serial != m_fastSerial) {
            return;
        }
        m_fastAppendScheduled = false;
        appendNextFastPreviewChunk();
    });
}

void WebPreviewController::appendNextFastPreviewChunk()
{
    if (m_pendingChunks.isEmpty()
        || !m_ready || !m_fastMode || !m_view->page()) {
        return;
    }
    const quint64 serial = m_fastSerial;
    const QString chunk = m_pendingChunks.takeFirst();
    const QString chunkHtml = sectionHtml(
        m_runtime->renderHtml(chunk, m_renderOptions),
        m_fastRenderedCount++);
    const bool finalChunk = m_pendingChunks.isEmpty();
    QJsonArray payload;
    payload.append(chunkHtml);
    const QString htmlJson = QString::fromUtf8(
        QJsonDocument(payload).toJson(QJsonDocument::Compact));
    const QString script = QStringLiteral(
        "(function(){"
        "try{"
        "if(!window.nebulaAppendMarkdownContent)return false;"
        "window.nebulaAppendMarkdownContent(%1[0],%2);"
        "return true;"
        "}catch(error){"
        "console.error('Nebula preview append:',error);"
        "return false;"
        "}"
        "})();")
        .arg(htmlJson,
             finalChunk ? QStringLiteral("true")
                        : QStringLiteral("false"));

    QPointer<WebPreviewController> guard(this);
    m_view->page()->runJavaScript(
        script,
        [guard, serial](const QVariant& accepted) {
            if (!guard || serial != guard->m_fastSerial) {
                return;
            }
            if (!accepted.toBool()) {
                guard->m_pendingChunks.clear();
                return;
            }
            if (guard->m_pendingChunks.isEmpty()) {
                guard->m_fastComplete = true;
            }
            if (guard->m_pendingHeading >= 0) {
                guard->scrollToHeading(guard->m_pendingHeading);
            }
            if (guard->m_fastAutoAppend
                || guard->m_fastAppendBatchRemaining > 0) {
                if (!guard->m_fastAutoAppend) {
                    --guard->m_fastAppendBatchRemaining;
                }
                guard->scheduleFastPreviewAppend();
            }
        });
}

bool WebPreviewController::updateFastPreviewSections(
    const QStringList& sections,
    const MarkdownRenderer::RenderOptions& options)
{
    if (!m_fastComplete || !m_ready || !m_fastMode
        || !m_view->page() || m_fastSources.isEmpty()) {
        return false;
    }
    bool unchanged =
        sections.size() == m_fastSources.size();
    for (int index = 0; unchanged && index < sections.size(); ++index) {
        unchanged =
            sections.at(index) == m_fastSources.at(index);
    }
    if (unchanged) {
        return true;
    }

    int firstChanged = 0;
    while (firstChanged < sections.size()
           && firstChanged < m_fastSources.size()
           && sections.at(firstChanged)
               == m_fastSources.at(firstChanged)) {
        ++firstChanged;
    }
    int oldEnd = m_fastSources.size() - 1;
    int newEnd = sections.size() - 1;
    while (oldEnd >= firstChanged && newEnd >= firstChanged
           && sections.at(newEnd)
               == m_fastSources.at(oldEnd)) {
        --oldEnd;
        --newEnd;
    }
    const int deleteCount = qMax(0, oldEnd - firstChanged + 1);
    const int replacementCount =
        qMax(0, newEnd - firstChanged + 1);
    if (deleteCount == 0 && replacementCount == 0) {
        return true;
    }

    QJsonArray replacementHtml;
    for (int index = 0; index < replacementCount; ++index) {
        replacementHtml.append(sectionHtml(
            m_runtime->renderHtml(
                sections.at(firstChanged + index), options),
            firstChanged + index));
    }
    const QString htmlJson = QString::fromUtf8(
        QJsonDocument(replacementHtml).toJson(QJsonDocument::Compact));
    const QString script = QStringLiteral(
        "(function(){"
        "try{"
        "if(!window.nebulaUpdateFastSections)return false;"
        "window.nebulaUpdateFastSections(%1,%2,%3);"
        "return true;"
        "}catch(error){"
        "console.error('Nebula preview section update:',error);"
        "return false;"
        "}"
        "})();")
        .arg(htmlJson)
        .arg(firstChanged)
        .arg(deleteCount);

    m_fastSources = sections;
    m_fastRenderedCount = sections.size();
    m_fastComplete = true;
    m_pendingChunks.clear();
    QPointer<WebPreviewController> guard(this);
    m_view->page()->runJavaScript(
        script,
        [guard](const QVariant& accepted) {
            if (guard && !accepted.toBool()) {
                guard->m_fastComplete = false;
            }
        });
    return true;
}

void WebPreviewController::resetFastState()
{
    ++m_fastSerial;
    m_fastAppendScheduled = false;
    m_pendingChunks.clear();
    m_fastSources.clear();
    m_fastRenderedCount = 0;
    m_fastComplete = false;
    m_nextFastHeadingIndex = 0;
}
