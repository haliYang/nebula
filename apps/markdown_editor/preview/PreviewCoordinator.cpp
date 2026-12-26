#include "PreviewCoordinator.h"

#include "MarkdownPreviewWidgets.h"
#include "PreviewDocumentBuilder.h"
#include "PreviewWebTheme.h"
#include "../app/StartupTrace.h"
#include "../ui/ContentZoom.h"
#include "../webengine_suite/WebEngineSuiteLoader.h"

#include "QmlMarkdownBlocks.h"
#include <nebula/markdown/MarkdownRuntime.h>

#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickImageProvider>
#include <QQuickView>
#include <QQuickWindow>
#include <QQuickWidget>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QToolButton>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

class PreviewBackgroundImageProvider final : public QQuickImageProvider
{
public:
    PreviewBackgroundImageProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    QImage requestImage(
        const QString& id, QSize* size,
        const QSize& requestedSize) override
    {
        Q_UNUSED(id)
        QImage image = m_image;
        if (size) {
            *size = image.size();
        }
        if (!requestedSize.isEmpty() && !image.isNull()) {
            image = image.scaled(
                requestedSize, Qt::KeepAspectRatio,
                Qt::SmoothTransformation);
        }
        return image;
    }

    void setImage(const QImage& image)
    {
        m_image = image;
    }

private:
    QImage m_image;
};

namespace {
QColor pageBackground(const PreviewStyle& style)
{
    return style.background.isValid() ? style.background : style.surface;
}

QString cssColor(QColor color)
{
    if (color.alpha() >= 255) {
        return color.name();
    }
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

}

PreviewCoordinator::PreviewCoordinator(
    MarkdownRuntime* runtime,
    QObject* qmlContext,
    QWidget* widgetParent,
    QObject* parent)
    : QObject(parent)
    , m_root(new QSplitter(Qt::Vertical, widgetParent))
    , m_stack(new QStackedWidget(m_root))
    , m_textPreview(new MarkdownPreviewBrowser(m_stack))
    , m_qmlHost(new QWidget(m_stack))
    , m_noticePage(new QWidget(m_stack))
    , m_noticeLabel(new QLabel(m_noticePage))
    , m_runtime(runtime)
    , m_backgroundProvider(new PreviewBackgroundImageProvider)
    , m_qmlContext(qmlContext)
{
    auto* splitter = qobject_cast<QSplitter*>(m_root);
    splitter->setObjectName(
        QStringLiteral("PreviewDevToolsSplitter"));
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(1);
    splitter->setAttribute(Qt::WA_TranslucentBackground);
    splitter->setAutoFillBackground(false);
    splitter->addWidget(m_stack);
    splitter->setStretchFactor(0, 3);

    m_stack->setObjectName(QStringLiteral("MarkdownPreviewStack"));
    m_stack->setAttribute(Qt::WA_TranslucentBackground);
    m_stack->setAutoFillBackground(false);
    m_textPreview->setAttribute(Qt::WA_TranslucentBackground);
    m_textPreview->setAutoFillBackground(false);
    m_textPreview->viewport()->setAttribute(
        Qt::WA_TranslucentBackground);
    m_textPreview->viewport()->setAutoFillBackground(false);
    m_textPreview->viewport()->installEventFilter(this);
    m_qmlHost->setObjectName(QStringLiteral("QmlPreviewHost"));
    m_qmlHost->setAttribute(Qt::WA_TranslucentBackground);
    m_qmlHost->setAutoFillBackground(false);
    m_qmlHost->hide();

    m_webHost = new QWidget(m_stack);
    m_webHost->setObjectName(QStringLiteral("WebPreviewHost"));
    m_webHost->setAttribute(Qt::WA_TranslucentBackground);
    m_webHost->setAutoFillBackground(false);
    m_webLayout = new QVBoxLayout(m_webHost);
    m_webLayout->setContentsMargins(0, 0, 0, 0);
    m_webLayout->setSpacing(0);
    m_browserBar = new QWidget(m_webHost);
    m_browserBar->setObjectName(QStringLiteral("HtmlBrowserBar"));
    m_browserBar->setAttribute(Qt::WA_TranslucentBackground);
    m_browserBar->setAutoFillBackground(false);
    auto* browserLayout = new QHBoxLayout(m_browserBar);
    browserLayout->setContentsMargins(6, 4, 6, 4);
    browserLayout->setSpacing(4);
    auto makeButton = [this, browserLayout](
                          const QString& text,
                          const QString& tooltip) {
        auto* button = new QToolButton(m_browserBar);
        button->setText(text);
        button->setToolTip(tooltip);
        button->setAutoRaise(true);
        browserLayout->addWidget(button);
        return button;
    };
    m_backButton = makeButton(
        QStringLiteral("←"), tr("后退"));
    m_forwardButton = makeButton(
        QStringLiteral("→"), tr("前进"));
    m_reloadButton = makeButton(
        QStringLiteral("⟳"), tr("刷新当前页面"));
    m_sourceButton = makeButton(
        QStringLiteral("源码"), tr("回到原始 HTML 内容"));
    m_addressEdit = new QLineEdit(m_browserBar);
    m_addressEdit->setObjectName(QStringLiteral("HtmlAddress"));
    m_addressEdit->setPlaceholderText(
        tr("输入网址，例如 https://www.qt.io"));
    browserLayout->addWidget(m_addressEdit, 1);
    auto* goButton = makeButton(
        QStringLiteral("打开"), tr("访问地址"));
    m_browserBar->hide();
    m_webLayout->addWidget(m_browserBar);
    connect(goButton, &QToolButton::clicked,
            this, &PreviewCoordinator::navigateAddress);
    connect(m_addressEdit, &QLineEdit::returnPressed,
            this, &PreviewCoordinator::navigateAddress);
    m_textPreview->setObjectName(QStringLiteral("MarkdownPreview"));
    m_textPreview->setFrameShape(QFrame::NoFrame);
    m_textPreview->setOpenLinks(false);
    m_textPreview->setOpenExternalLinks(false);
    connect(m_textPreview, &QTextBrowser::anchorClicked,
            this, [this](const QUrl& url) {
                const QString scheme = url.scheme().toLower();
                if (scheme == QStringLiteral("http")
                    || scheme == QStringLiteral("https")) {
                    QDesktopServices::openUrl(url);
                } else if (scheme.isEmpty()
                           && url.toString().startsWith(
                               QLatin1Char('#'))) {
                    m_textPreview->scrollToAnchor(url.fragment());
                } else {
                    emit linkActivated(url);
                }
            });

    m_noticePage->setObjectName(
        QStringLiteral("MarkdownPreviewNotice"));
    auto* noticeLayout = new QVBoxLayout(m_noticePage);
    noticeLayout->setContentsMargins(32, 28, 32, 28);
    m_noticeLabel->setObjectName(
        QStringLiteral("MarkdownPreviewNoticeLabel"));
    m_noticeLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_noticeLabel->setWordWrap(true);
    m_noticeLabel->setTextFormat(Qt::RichText);
    noticeLayout->addWidget(m_noticeLabel);
    noticeLayout->addStretch(1);

    m_stack->addWidget(m_textPreview);
    m_stack->addWidget(m_webHost);
    m_stack->addWidget(m_noticePage);
    m_stack->setCurrentWidget(m_textPreview);

    connect(
        m_textPreview->verticalScrollBar(),
        &QScrollBar::valueChanged, this, [this](int value) {
            QScrollBar* bar =
                m_textPreview->verticalScrollBar();
            const qreal ratio = bar->maximum() > 0
                ? static_cast<qreal>(value) / bar->maximum()
                : 0.0;
            updateScrollRatio(ratio);
        });
}

bool PreviewCoordinator::ensureWebPreview()
{
    if (m_web) {
        return true;
    }
    StartupTrace::mark(QStringLiteral("preview.webengine.ensure"));
    m_web =
        Nebula::WebEngineSuite::webEngineSuiteLoader().createPreview(
        m_runtime, m_webHost, this);
    if (!m_web) {
        showNotice(tr(
            "<h3>WebEngine 预览插件不可用</h3>"
            "<p style=\"margin-top:8px;\">%1</p>")
            .arg(Nebula::WebEngineSuite::webEngineSuiteLoader()
                     .errorString()
                     .toHtmlEscaped()));
        return false;
    }
    StartupTrace::mark(QStringLiteral("preview.webengine.created"));
    m_webLayout->addWidget(m_web->view(), 1);
    connectWebPreview();
    m_web->setDocumentCss(PreviewWebTheme::css(m_style));
    m_web->setBackground(
        m_contentType == PreviewContentType::Html
                || m_contentType == PreviewContentType::Pdf
            ? QColor(Qt::white) : QColor(Qt::transparent));
    syncBrowserControls();
    return true;
}

void PreviewCoordinator::connectWebPreview()
{
    QObject* webObject = m_web->object();
    if (webObject) {
        QObject::connect(
            webObject,
            SIGNAL(textSelectionChanged(QString,QPoint)),
            this,
            SIGNAL(textSelectionChanged(QString,QPoint)));
    }
    connect(m_backButton, &QToolButton::clicked, this,
            [this] {
                if (m_web) {
                    m_web->goBack();
                }
            });
    connect(m_forwardButton, &QToolButton::clicked, this,
            [this] {
                if (m_web) {
                    m_web->goForward();
                }
            });
    connect(m_reloadButton, &QToolButton::clicked, this,
            [this] {
                if (m_web) {
                    m_web->reload();
                }
            });
    connect(m_sourceButton, &QToolButton::clicked, this,
            [this] {
                if (m_web) {
                    m_web->reloadSource();
                }
            });
    connect(
        webObject, SIGNAL(urlChanged(QUrl)),
        this, SLOT(handleWebUrlChanged(QUrl)));
    connect(
        webObject, SIGNAL(loadFinished(bool)),
        this, SLOT(handleWebLoadFinished(bool)));
    connect(
        webObject, SIGNAL(scrollRatioChanged(qreal)),
        this, SLOT(handleWebScrollRatio(qreal)));
    connect(
        webObject, SIGNAL(currentHeadingChanged(int)),
        this, SLOT(handleWebCurrentHeading(int)));
    connect(
        webObject, SIGNAL(taskToggleRequested(int)),
        this, SLOT(handleWebTaskToggle(int)));
    connect(
        webObject,
        SIGNAL(mermaidExportRequested(QString,QString)),
        this, SLOT(handleWebMermaidExport(QString,QString)));
    connect(
        webObject, SIGNAL(linkActivated(QUrl)),
        this, SLOT(handleWebLink(QUrl)));
    connect(
        webObject, SIGNAL(wikiLinkActivated(QString)),
        this, SLOT(handleWebWikiLink(QString)));
    connect(
        webObject, SIGNAL(documentLinkActivated(QString)),
        this, SLOT(handleWebDocumentLink(QString)));
    connect(
        webObject, SIGNAL(tableEditorRequested(int)),
        this, SIGNAL(tableEditorRequested(int)));
    connect(
        webObject, SIGNAL(shellLoading()),
        this, SLOT(handleWebShellLoading()));
    connect(
        webObject, SIGNAL(ready()),
        this, SLOT(handleWebReady()));
}

bool PreviewCoordinator::eventFilter(
    QObject* watched, QEvent* event)
{
    QWidget* watchedWidget = qobject_cast<QWidget*>(watched);
    const bool qmlPreviewWidget =
        m_qmlPreview
        && (watched == m_qmlPreview
            || (watchedWidget
                && m_qmlPreview->isAncestorOf(watchedWidget)));
    if (qmlPreviewWidget && event->type() == QEvent::Wheel) {
        auto* wheelEvent = static_cast<QWheelEvent*>(event);
        if (wheelEvent->modifiers().testFlag(Qt::ControlModifier)) {
            int delta = wheelEvent->angleDelta().y();
            if (delta == 0) {
                delta = wheelEvent->pixelDelta().y();
            }
            if (delta != 0) {
                m_qmlZoomWheelRemainder += delta;
                const int steps = qBound(
                    -5,
                    m_qmlZoomWheelRemainder / ContentZoom::kWheelStep,
                    5);
                if (steps == 0) {
                    wheelEvent->accept();
                    return true;
                }
                m_qmlZoomWheelRemainder -=
                    steps * ContentZoom::kWheelStep;
                const int nextZoom = qBound(
                    ContentZoom::kMinimumPercent,
                    m_qmlZoomPercent
                        + steps * ContentZoom::kPercentStep,
                    ContentZoom::kMaximumPercent);
                if (nextZoom != m_qmlZoomPercent) {
                    m_qmlZoomPercent = nextZoom;
                    applyQmlZoom();
                }
                wheelEvent->accept();
                return true;
            }
        } else {
            m_qmlZoomWheelRemainder = 0;
        }
    }
    if (watched == m_textPreview->viewport()
        && event->type() == QEvent::MouseButtonRelease) {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            QTimer::singleShot(
                0, this,
                &PreviewCoordinator::emitTextPreviewSelection);
        }
    }
    return QObject::eventFilter(watched, event);
}

void PreviewCoordinator::emitTextPreviewSelection()
{
    if (!m_textPreview
        || m_stack->currentWidget() != m_textPreview) {
        return;
    }
    const QTextCursor cursor =
        m_textPreview->textCursor();
    if (!cursor.hasSelection()) {
        emit textSelectionChanged(QString(), QPoint());
        return;
    }
    QString text = cursor.selectedText();
    text.replace(
        QChar::ParagraphSeparator, QLatin1Char('\n'));
    text.replace(
        QChar::LineSeparator, QLatin1Char('\n'));
    text = text.trimmed();
    if (text.isEmpty()) {
        emit textSelectionChanged(QString(), QPoint());
        return;
    }
    const QRect selectionRect =
        m_textPreview->cursorRect(cursor);
    emit textSelectionChanged(
        text,
        m_textPreview->viewport()->mapToGlobal(
            selectionRect.bottomRight() + QPoint(8, 8)));
}

void PreviewCoordinator::handleWebReady()
{
    const bool markdownWebPreview =
        m_contentType == PreviewContentType::Markdown
        && m_backend == MarkdownRenderer::Backend::WebEngine;
    if (m_contentType == PreviewContentType::Html
        || m_contentType == PreviewContentType::Pdf
        || m_contentType == PreviewContentType::StructuredSource
        || markdownWebPreview) {
        m_webFallbackActive = false;
        m_stack->setCurrentWidget(m_webHost);
    }
}

void PreviewCoordinator::handleWebUrlChanged(const QUrl& url)
{
    const QString scheme = url.scheme().toLower();
    const bool internalPdfPage =
        scheme == QStringLiteral("chrome-extension")
        || scheme == QStringLiteral("chrome");
    if (m_addressEdit && internalPdfPage
        && m_web && !m_web->pdfSource().isEmpty()) {
        const QUrl source = m_web->pdfSource();
        m_addressEdit->setText(
            source.isLocalFile()
                ? QDir::toNativeSeparators(source.toLocalFile())
                : source.toString());
    } else if (m_addressEdit && !internalPdfPage) {
        m_addressEdit->setText(
            scheme == QStringLiteral("about")
                ? QString() : url.toString());
    }
    syncBrowserControls();
}

void PreviewCoordinator::handleWebLoadFinished(bool)
{
    syncBrowserControls();
}

void PreviewCoordinator::handleWebShellLoading()
{
    if (m_contentType == PreviewContentType::Markdown
        && m_backend == MarkdownRenderer::Backend::WebEngine
        && m_web) {
        if (m_web->isFastMode()) {
            showNotice(tr(
                "<h3 style=\"color:%1;margin:0 0 10px 0;\">"
                "正在准备 WebEngine 预览</h3>"
                "<p style=\"margin:0;\">"
                "正文加载完成后会立即显示。</p>")
                .arg(m_style.accent.name()));
        } else if (!m_webFallbackActive) {
            m_stack->setCurrentWidget(m_webHost);
        }
    }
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

QWidget* PreviewCoordinator::widget() const
{
    return m_root;
}

void PreviewCoordinator::setBackend(
    MarkdownRenderer::Backend backend)
{
    m_backend = backend;
    if (backend != MarkdownRenderer::Backend::WebEngine) {
        m_webFallbackActive = false;
        if (m_web) {
            m_web->showDevTools(false);
        }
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
    m_style = style;
    m_contentType = PreviewContentType::Markdown;
    m_browserBar->hide();
    m_sourceButton->hide();
    detachQmlPreview();
    m_stack->setCurrentWidget(m_textPreview);
    m_textPreview->document()->setBaseUrl(options.baseUrl);
    const QString html =
        m_runtime->renderHtml(markdown, options);
    m_textPreview->setHtml(
        PreviewDocumentBuilder::qtDocument(
            PreviewDocumentBuilder::injectHeadingAnchors(html)));
    m_webFallbackActive = true;
    QTimer::singleShot(0, this, [this, scrollRatio] {
        QScrollBar* bar = m_textPreview->verticalScrollBar();
        bar->setValue(qRound(scrollRatio * bar->maximum()));
    });
}

void PreviewCoordinator::ensureQmlPreview()
{
    if (!m_qmlPreview) {
        m_qmlPreview = new QQuickWidget(m_stack);
        m_qmlPreview->setObjectName(
            QStringLiteral("QmlMarkdownPreview"));
        m_qmlPreview->setResizeMode(
            QQuickWidget::SizeRootObjectToView);
        m_qmlPreview->setClearColor(Qt::transparent);
        m_qmlPreview->engine()->addImageProvider(
            QStringLiteral("nebulaPreviewBackground"),
            m_backgroundProvider);
        m_qmlPreview->rootContext()->setContextProperty(
            QStringLiteral("markdownEditor"), m_qmlContext);
        m_stack->addWidget(m_qmlPreview);
        m_qmlPreview->installEventFilter(this);
        const QList<QWidget*> children =
            m_qmlPreview->findChildren<QWidget*>();
        for (QWidget* child : children) {
            child->installEventFilter(this);
        }
    }
    const QUrl previewUrl(QStringLiteral(
        "qrc:/markdown-editor/qml/MarkdownPreview.qml"));
    if (m_qmlPreview->source() != previewUrl) {
        m_qmlPreview->setSource(previewUrl);
    }
    if (m_qmlPreview->parent() != m_stack) {
        m_qmlPreview->setParent(m_stack);
    }
    if (m_stack->indexOf(m_qmlPreview) < 0) {
        m_stack->addWidget(m_qmlPreview);
    }
    if (!m_qmlScrollConnected) {
        if (QQuickItem* root = m_qmlPreview->rootObject()) {
            m_qmlScrollConnection = connect(
                root, SIGNAL(scrollRatioReported(qreal)),
                this, SLOT(handleQmlScrollRatio(qreal)));
            if (m_qmlScrollConnection) {
                m_qmlScrollConnected = true;
            }
        }
    }
    applyQmlZoom();
}

void PreviewCoordinator::applyQmlZoom()
{
    if (!m_qmlPreview) {
        return;
    }
    if (QQuickItem* root = m_qmlPreview->rootObject()) {
        root->setProperty(
            "zoomFactor",
            m_qmlZoomPercent / 100.0);
    }
}

void PreviewCoordinator::handleQmlScrollRatio(qreal ratio)
{
    updateScrollRatio(ratio);
}

void PreviewCoordinator::ensureImageViewer()
{
    if (m_imagePreview) {
        return;
    }
    m_imagePreview = new QQuickWidget(m_stack);
    m_imagePreview->setObjectName(
        QStringLiteral("QmlImageViewer"));
    m_imagePreview->setResizeMode(
        QQuickWidget::SizeRootObjectToView);
    m_imagePreview->setClearColor(Qt::transparent);
    m_imagePreview->setSource(QUrl(
        QStringLiteral(
            "qrc:/markdown-editor/qml/ImageViewer.qml")));
    m_stack->addWidget(m_imagePreview);
}

void PreviewCoordinator::ensureVideoViewer()
{
    if (m_videoView) {
        return;
    }
    m_videoView = new QQuickView;
    m_videoView->setResizeMode(
        QQuickView::SizeRootObjectToView);
    m_videoView->setColor(Qt::transparent);
    m_videoHost = QWidget::createWindowContainer(
        m_videoView, m_stack);
    m_videoHost->setObjectName(
        QStringLiteral("QmlVideoViewer"));
    m_videoView->setSource(QUrl(
        QStringLiteral(
            "qrc:/markdown-editor/qml/VideoViewer.qml")));
    if (QQuickItem* videoRoot = m_videoView->rootObject()) {
        connect(videoRoot, SIGNAL(fullscreenRequested(bool)),
                this, SLOT(setVideoFullscreen(bool)));
    }
    m_stack->addWidget(m_videoHost);
}

void PreviewCoordinator::detachQmlPreview()
{
    if (m_qmlPreview) {
        disconnect(m_qmlScrollConnection);
        m_qmlScrollConnected = false;
        if (m_stack->indexOf(m_qmlPreview) >= 0) {
            m_stack->removeWidget(m_qmlPreview);
        }
        m_qmlPreview->hide();
        m_qmlPreview->setAttribute(
            Qt::WA_DontShowOnScreen, true);
        if (m_qmlPreview->source().isValid()) {
            m_qmlPreview->setSource(QUrl(QStringLiteral(
                "qrc:/markdown-editor/qml/MarkdownPreviewHidden.qml")));
        }
        if (QQuickWindow* window = m_qmlPreview->quickWindow()) {
            window->hide();
        }
        m_qmlPreview->setParent(m_qmlHost);
        m_qmlHost->hide();
    }
}

void PreviewCoordinator::applyImageViewerStyle(
    const PreviewStyle& style)
{
    if (!m_imagePreview) {
        return;
    }
    if (QQuickItem* root = m_imagePreview->rootObject()) {
        root->setProperty("darkTheme", style.darkTheme);
        root->setProperty("backgroundColor", style.codeSurface);
        root->setProperty("surfaceColor", style.surface);
        root->setProperty("foregroundColor", style.text);
        root->setProperty("mutedColor", style.muted);
        root->setProperty("accentColor", style.accent);
        root->setProperty("borderColor", style.border);
    }
}

void PreviewCoordinator::applyVideoViewerStyle(
    const PreviewStyle& style)
{
    if (!m_videoView) {
        return;
    }
    if (QQuickItem* root = m_videoView->rootObject()) {
        root->setProperty("darkTheme", style.darkTheme);
        root->setProperty("backgroundColor", style.codeSurface);
        root->setProperty("surfaceColor", style.surface);
        root->setProperty("foregroundColor", style.text);
        root->setProperty("mutedColor", style.muted);
        root->setProperty("accentColor", style.accent);
        root->setProperty("borderColor", style.border);
    }
}

void PreviewCoordinator::render(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const PreviewStyle& style,
    qreal scrollRatio,
    PreviewContentType contentType)
{
    if (m_contentType == PreviewContentType::Video) {
        pauseVideo();
    }
    m_renderOptions = options;
    m_style = style;
    m_backgroundProvider->setImage(style.backgroundImage);
    m_contentType = contentType;
    if (contentType != PreviewContentType::Markdown) {
        m_webFallbackActive = false;
    }
    const bool browserDocument =
        contentType == PreviewContentType::Html
        || contentType == PreviewContentType::Pdf;
    m_browserBar->setVisible(browserDocument);
    m_sourceButton->setVisible(
        contentType == PreviewContentType::Html);
    if (m_web) {
        m_web->setDocumentCss(PreviewWebTheme::css(style));
        m_web->setBackground(
            browserDocument
                ? QColor(Qt::white) : QColor(Qt::transparent));
    }
    QFont previewFont(style.sansFamily);
    QString previewSize = style.bodySize;
    previewSize.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool previewSizeOk = false;
    const qreal previewPoints =
        previewSize.trimmed().toDouble(&previewSizeOk);
    previewFont.setPointSizeF(
        previewSizeOk && previewPoints > 0 ? previewPoints : 10.0);
    m_textPreview->document()->setDefaultFont(previewFont);
    if (contentType == PreviewContentType::Html) {
        detachQmlPreview();
        if (!ensureWebPreview()) {
            m_textPreview->document()->setBaseUrl(options.baseUrl);
            m_textPreview->setHtml(markdown);
            m_stack->setCurrentWidget(m_textPreview);
            return;
        }
        m_stack->setCurrentWidget(m_webHost);
        m_web->renderHtmlDocument(markdown, options.baseUrl);
        m_web->setScrollRatio(scrollRatio);
        return;
    }
    if (contentType == PreviewContentType::Pdf) {
        return;
    }
    if (contentType == PreviewContentType::Image) {
        return;
    }
    if (contentType == PreviewContentType::Video) {
        return;
    }
    if (contentType == PreviewContentType::StructuredSource) {
        return;
    }
    if (contentType == PreviewContentType::Text) {
        detachQmlPreview();
        if (!ensureWebPreview()) {
            m_textPreview->setPlainText(markdown);
            m_stack->setCurrentWidget(m_textPreview);
            return;
        }
        m_browserBar->hide();
        m_stack->setCurrentWidget(m_webHost);
        const QString document = QStringLiteral(
            "<!doctype html><html><head><meta charset=\"utf-8\">"
            "<style>html,body{margin:0;padding:0;background:%1;"
            "color:%2;}body{padding:0 28px 24px;}pre{margin:0;"
            "white-space:pre-wrap;overflow-wrap:anywhere;"
            "font-family:'%3';font-size:%4;line-height:1.62;}"
            "::selection{background:%5;}</style></head>"
            "<body><pre>%6</pre></body></html>")
            .arg(cssColor(pageBackground(style)), style.text.name(),
                 style.monoFamily, style.bodySize,
                 style.selection.name(),
                 markdown.toHtmlEscaped());
        m_web->renderHtmlDocument(document, options.baseUrl);
        setScrollRatio(scrollRatio);
        return;
    }
    if (m_backend != MarkdownRenderer::Backend::QmlNative) {
        detachQmlPreview();
    }
    switch (m_backend) {
    case MarkdownRenderer::Backend::QtMarkdown: {
        m_stack->setCurrentWidget(m_textPreview);
        m_textPreview->document()->setDocumentMargin(0);
        m_textPreview->document()->setDefaultStyleSheet(
            QStringLiteral(
                "body{color:%1;font-family:'%2';font-size:%3;line-height:1.65}"
                "h1,h2,h3{color:%4}"
                "pre{background:%5;color:%6}")
                .arg(style.text.name(),
                     style.sansFamily,
                     style.bodySize,
                     style.accent.name(),
                     style.codeSurface.name(),
                     style.codeText.name()));
        MarkdownRenderer::renderQtMarkdown(
            m_textPreview->document(), markdown, options);
        QScrollBar* bar = m_textPreview->verticalScrollBar();
        bar->setValue(qRound(scrollRatio * bar->maximum()));
        break;
    }
    case MarkdownRenderer::Backend::WebEngine:
        if (!ensureWebPreview()) {
            m_stack->setCurrentWidget(m_textPreview);
            const QString html =
                m_runtime->renderHtml(markdown, options);
            m_textPreview->document()->setBaseUrl(options.baseUrl);
            m_textPreview->setHtml(
                PreviewDocumentBuilder::qtDocument(
                    PreviewDocumentBuilder::injectHeadingAnchors(html)));
            break;
        }
        if (!m_webFallbackActive) {
            m_stack->setCurrentWidget(m_webHost);
        }
        m_web->renderMarkdown(markdown, options);
        m_web->setScrollRatio(scrollRatio);
        break;
    case MarkdownRenderer::Backend::QmlNative: {
        ensureQmlPreview();
        m_qmlPreview->setAttribute(
            Qt::WA_DontShowOnScreen, false);
        m_qmlPreview->show();
        m_stack->setCurrentWidget(m_qmlPreview);
        if (QQuickItem* root = m_qmlPreview->rootObject()) {
            const QVariant blocks =
                QmlMarkdownBlocks::parse(markdown, options);
            root->setProperty(
                "blocks", blocks);
            root->setProperty("darkTheme", style.darkTheme);
            root->setProperty("backgroundColor", pageBackground(style));
            root->setProperty(
                "backgroundBaseColor", style.backgroundBase);
            root->setProperty(
                "backgroundImageSource",
                style.backgroundImageSource);
            root->setProperty(
                "backgroundImageOpacity",
                style.backgroundImageOpacity);
            root->setProperty("foregroundColor", style.text);
            root->setProperty("mutedColor", style.muted);
            root->setProperty("accentColor", style.accent);
            root->setProperty("selectionColor", style.selection);
            root->setProperty("borderColor", style.border);
            root->setProperty("codeSurfaceColor", style.codeSurface);
            root->setProperty("codeTextColor", style.codeText);
            root->setProperty("successColor", style.success);
            root->setProperty("errorColor", style.error);
            root->setProperty("sansFamily", style.sansFamily);
            root->setProperty("monoFamily", style.monoFamily);
            root->setProperty("bodyPixelSize", style.bodyPixelSize);
            root->setProperty("codePixelSize", style.codePixelSize);
        }
        setScrollRatio(scrollRatio);
        break;
    }
    case MarkdownRenderer::Backend::Md4c: {
        m_stack->setCurrentWidget(m_textPreview);
        const QString html =
            m_runtime->renderHtml(markdown, options);
        m_textPreview->document()->setBaseUrl(options.baseUrl);
        m_textPreview->setHtml(
            PreviewDocumentBuilder::qtDocument(
                PreviewDocumentBuilder::injectHeadingAnchors(html)));
        setScrollRatio(scrollRatio);
        break;
    }
    }
}

void PreviewCoordinator::renderPdf(
    const QUrl& source,
    const PreviewStyle& style)
{
    if (m_contentType == PreviewContentType::Video) {
        pauseVideo();
    }
    m_style = style;
    m_contentType = PreviewContentType::Pdf;
    m_browserBar->show();
    m_sourceButton->hide();
    if (!ensureWebPreview()) {
        return;
    }
    m_web->setBackground(Qt::white);
    if (m_addressEdit) {
        m_addressEdit->setText(
            source.isLocalFile()
                ? QDir::toNativeSeparators(source.toLocalFile())
                : source.toString());
    }
    detachQmlPreview();
    m_stack->setCurrentWidget(m_webHost);
    m_web->renderPdfDocument(source);
}

void PreviewCoordinator::renderImage(
    const QUrl& source,
    const QString& fileName,
    const PreviewStyle& style)
{
    if (m_contentType == PreviewContentType::Video) {
        pauseVideo();
    }
    m_style = style;
    m_contentType = PreviewContentType::Image;
    m_browserBar->hide();
    if (m_web) {
        m_web->showDevTools(false);
    }
    detachQmlPreview();
    ensureImageViewer();
    applyImageViewerStyle(style);
    m_imagePreview->setAttribute(
        Qt::WA_DontShowOnScreen, false);
    if (QQuickItem* root = m_imagePreview->rootObject()) {
        root->setProperty("fileName", fileName);
        root->setProperty(
            "animatedImage",
            fileName.endsWith(
                QStringLiteral(".gif"), Qt::CaseInsensitive));
        root->setProperty("imageSource", source);
    }
    m_imagePreview->show();
    m_stack->setCurrentWidget(m_imagePreview);
}

void PreviewCoordinator::renderVideo(
    const QUrl& source,
    const QString& fileName,
    const PreviewStyle& style)
{
    m_style = style;
    m_contentType = PreviewContentType::Video;
    m_browserBar->hide();
    if (m_web) {
        m_web->showDevTools(false);
    }
    detachQmlPreview();
    ensureVideoViewer();
    applyVideoViewerStyle(style);
    if (QQuickItem* root = m_videoView->rootObject()) {
        root->setProperty("active", true);
        root->setProperty("fileName", fileName);
        root->setProperty("videoSource", source);
    }
    m_videoHost->show();
    m_stack->setCurrentWidget(m_videoHost);
}

void PreviewCoordinator::renderStructuredSource(
    const QString& source,
    const QString& language,
    const QString& diagnostic,
    bool valid,
    const PreviewStyle& style)
{
    if (m_contentType == PreviewContentType::Video) {
        pauseVideo();
    }
    m_style = style;
    m_contentType = PreviewContentType::StructuredSource;
    m_browserBar->hide();
    if (!ensureWebPreview()) {
        return;
    }
    m_web->showDevTools(false);
    m_web->setBackground(Qt::transparent);
    detachQmlPreview();
    m_stack->setCurrentWidget(m_webHost);
    m_web->renderHtmlDocument(
        PreviewDocumentBuilder::structuredSourceDocument(
            source, language, diagnostic, valid),
        QUrl());
}

void PreviewCoordinator::pauseVideo()
{
    if (!m_videoView) {
        return;
    }
    if (QQuickItem* root = m_videoView->rootObject()) {
        QMetaObject::invokeMethod(root, "deactivate");
    }
    if (m_root && m_root->window()
        && m_root->window()->isFullScreen()) {
        setVideoFullscreen(false);
    }
}

void PreviewCoordinator::setVideoFullscreen(bool fullscreen)
{
    if (m_videoView) {
        if (QQuickItem* root = m_videoView->rootObject()) {
            root->setProperty("fullscreen", fullscreen);
        }
    }
    QWidget* window = m_root ? m_root->window() : nullptr;
    if (!window) {
        return;
    }
    if (fullscreen) {
        if (!window->isFullScreen()) {
            m_videoWindowWasMaximized = window->isMaximized();
            window->showFullScreen();
        }
    } else if (window->isFullScreen()) {
        if (m_videoWindowWasMaximized) {
            window->showMaximized();
        } else {
            window->showNormal();
        }
    }
}

void PreviewCoordinator::startFastPreviewFromSource(
    const QString& markdown,
    bool autoAppend,
    const MarkdownRenderer::RenderOptions& options)
{
    if (!ensureWebPreview()) {
        return;
    }
    m_web->startFastPreviewFromSource(
        markdown, autoAppend, options);
}

void PreviewCoordinator::setScrollRatio(qreal ratio)
{
    m_currentScrollRatio =
        qBound<qreal>(0.0, ratio, 1.0);
    ratio = m_currentScrollRatio;
    if (m_contentType == PreviewContentType::Image
        || m_contentType == PreviewContentType::Video) {
        return;
    }
    if (m_contentType == PreviewContentType::Html
        || m_contentType == PreviewContentType::Pdf
        || m_contentType == PreviewContentType::StructuredSource
        || m_contentType == PreviewContentType::Text
        || m_backend == MarkdownRenderer::Backend::WebEngine) {
        if (m_web) {
            m_web->setScrollRatio(ratio);
        }
        return;
    }
    if (m_backend == MarkdownRenderer::Backend::QmlNative) {
        if (m_qmlPreview) {
            QQuickItem* root = m_qmlPreview->rootObject();
            if (!root) {
                return;
            }
            root->setProperty("scrollRatio", ratio);
            root->setProperty(
                "scrollSerial", ++m_qmlScrollSerial);
        }
        return;
    }
    QScrollBar* bar = m_textPreview->verticalScrollBar();
    bar->setValue(qRound(ratio * bar->maximum()));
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
    const QString& title,
    const QStringList& allHeadings)
{
    auto alignTextPreview =
        [this, headingIndex](QTextDocument* document) {
            if (!document) {
                return false;
            }
            int seen = 0;
            for (QTextBlock block = document->begin();
                 block.isValid(); block = block.next()) {
                if (block.blockFormat().headingLevel() <= 0) {
                    continue;
                }
                if (seen++ == headingIndex) {
                    QTextCursor cursor(block);
                    m_textPreview->setTextCursor(cursor);
                    m_textPreview->ensureCursorVisible();
                    const int viewportY =
                        m_textPreview->cursorRect(cursor).top();
                    QScrollBar* bar =
                        m_textPreview->verticalScrollBar();
                    bar->setValue(bar->value() + viewportY - 8);
                    return true;
                }
            }
            return false;
        };

    if (m_backend == MarkdownRenderer::Backend::QtMarkdown) {
        if (!alignTextPreview(m_textPreview->document())) {
            QTextCursor fallback =
                m_textPreview->document()->find(title, 0);
            if (!fallback.isNull()) {
                m_textPreview->setTextCursor(fallback);
                m_textPreview->ensureCursorVisible();
            }
        }
        return;
    }
    if (m_backend == MarkdownRenderer::Backend::Md4c
        && alignTextPreview(m_textPreview->document())) {
        return;
    }
    if (m_backend == MarkdownRenderer::Backend::WebEngine) {
        if (m_web) {
            m_web->scrollToHeading(headingIndex);
        }
        return;
    }
    if (m_backend == MarkdownRenderer::Backend::QmlNative) {
        if (!m_qmlPreview) {
            return;
        }
        QQuickItem* root = m_qmlPreview->rootObject();
        QQuickItem* viewport = root
            ? root->findChild<QQuickItem*>(
                  QStringLiteral("markdownViewport"))
            : nullptr;
        QQuickItem* content = root
            ? root->findChild<QQuickItem*>(
                  QStringLiteral("markdownContent"))
            : nullptr;
        QQuickItem* heading = root
            ? root->findChild<QQuickItem*>(
                  QStringLiteral("markdownHeading%1").arg(headingIndex))
            : nullptr;
        if (viewport && content && heading) {
            const QPointF target =
                heading->mapToItem(content, QPointF(0, 0));
            const qreal maximum = qMax<qreal>(
                0,
                viewport->property("contentHeight").toReal()
                    - viewport->height());
            viewport->setProperty(
                "contentY", qBound<qreal>(0, target.y() - 8, maximum));
            return;
        }
        return;
    }
    m_textPreview->scrollToAnchor(
        QStringLiteral("md-heading-%1").arg(headingIndex));
}

void PreviewCoordinator::applyStyle(const PreviewStyle& style)
{
    m_style = style;
    m_backgroundProvider->setImage(style.backgroundImage);
    m_noticeLabel->setStyleSheet(
        QStringLiteral(
            "QLabel#MarkdownPreviewNoticeLabel{"
            "color:%1;background:transparent;"
            "font-family:'%2';font-size:%3;line-height:1.7;}")
            .arg(style.text.name(),
                 style.sansFamily, style.bodySize));
    if (m_web) {
        m_web->setDocumentCss(PreviewWebTheme::css(style));
        m_web->setBackground(
            m_contentType == PreviewContentType::Html
                    || m_contentType == PreviewContentType::Pdf
                ? QColor(Qt::white) : QColor(Qt::transparent));
    }
    if (m_qmlPreview) {
        if (QQuickItem* root = m_qmlPreview->rootObject()) {
            root->setProperty(
                "backgroundColor", pageBackground(style));
            root->setProperty(
                "backgroundBaseColor", style.backgroundBase);
            root->setProperty(
                "backgroundImageSource",
                style.backgroundImageSource);
            root->setProperty(
                "backgroundImageOpacity",
                style.backgroundImageOpacity);
        }
    }
    applyImageViewerStyle(style);
    applyVideoViewerStyle(style);
}

void PreviewCoordinator::showNotice(const QString& html)
{
    m_noticeLabel->setText(html);
    m_stack->setCurrentWidget(m_noticePage);
}

void PreviewCoordinator::openInternalAnchor(const QString& fragment)
{
    if (m_backend == MarkdownRenderer::Backend::QmlNative) {
        static const QRegularExpression headingFragment(
            QStringLiteral("^md-heading-(\\d+)$"));
        const auto match = headingFragment.match(fragment);
        if (match.hasMatch()) {
            scrollToHeading(
                match.captured(1).toInt(), QString(), QStringList());
        }
        return;
    }
    m_textPreview->scrollToAnchor(fragment);
}

void PreviewCoordinator::showDevTools(
    bool visible)
{
    if (visible) {
        ensureWebPreview();
    }
    if (!m_web) {
        return;
    }
    m_web->showDevTools(visible);
    if (auto* splitter = qobject_cast<QSplitter*>(m_root)) {
        if (QWidget* devTools = m_web->devToolsView();
            devTools && splitter->indexOf(devTools) < 0) {
            splitter->addWidget(devTools);
            splitter->setStretchFactor(1, 1);
        }
        const int availableHeight =
            qMax(480, splitter->height());
        const int devToolsHeight =
            qMax(220, availableHeight / 3);
        splitter->setSizes(
            {availableHeight - devToolsHeight,
             devToolsHeight});
    }
}

void PreviewCoordinator::goBack()
{
    if (m_web) {
        m_web->goBack();
    }
}

bool PreviewCoordinator::canGoBack() const
{
    return m_web && m_web->canGoBack();
}

void PreviewCoordinator::goForward()
{
    if (m_web) {
        m_web->goForward();
    }
}

bool PreviewCoordinator::canGoForward() const
{
    return m_web && m_web->canGoForward();
}

void PreviewCoordinator::reload()
{
    if (m_web) {
        m_web->reload();
    }
}

void PreviewCoordinator::navigateAddress()
{
    if (!m_addressEdit) {
        return;
    }
    QString value = m_addressEdit->text().trimmed();
    if (value.isEmpty()) {
        return;
    }
    QUrl url = QUrl::fromUserInput(value);
    if (url.scheme().isEmpty()) {
        url = QUrl(QStringLiteral("https://") + value);
    }
    if (url.isLocalFile()) {
        if (QFileInfo::exists(url.toLocalFile())) {
            if (ensureWebPreview()) {
                m_web->navigateTo(url);
            }
        }
        return;
    }
    if (!url.isValid() || url.host().isEmpty()) {
        return;
    }
    if (!ensureWebPreview()) {
        return;
    }
    m_web->navigateTo(url);
}

void PreviewCoordinator::syncBrowserControls()
{
    if (m_backButton) {
        m_backButton->setEnabled(canGoBack());
    }
    if (m_forwardButton) {
        m_forwardButton->setEnabled(canGoForward());
    }
}

bool PreviewCoordinator::isFastMode() const
{
    return m_web && m_web->isFastMode();
}

int PreviewCoordinator::fastRenderedCount() const
{
    return m_web ? m_web->fastRenderedCount() : 0;
}
