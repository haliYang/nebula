#include "PreviewCoordinator.h"

#include "MarkdownPreviewWidgets.h"
#include "PreviewDocumentBuilder.h"
#include "WebPreviewController.h"

#include <nebula/markdown/MarkdownRuntime.h>

#include <QDesktopServices>
#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QQuickWidget>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEngineView>

PreviewCoordinator::PreviewCoordinator(
    MarkdownRuntime* runtime,
    QObject* qmlContext,
    QWidget* widgetParent,
    QObject* parent)
    : QObject(parent)
    , m_root(new QSplitter(Qt::Vertical, widgetParent))
    , m_stack(new QStackedWidget(m_root))
    , m_textPreview(new MarkdownPreviewBrowser(m_stack))
    , m_qmlPreview(new QQuickWidget(m_stack))
    , m_noticePage(new QWidget(m_stack))
    , m_noticeLabel(new QLabel(m_noticePage))
    , m_web(new WebPreviewController(runtime, widgetParent, this))
    , m_runtime(runtime)
{
    auto* splitter = qobject_cast<QSplitter*>(m_root);
    splitter->setObjectName(
        QStringLiteral("PreviewDevToolsSplitter"));
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(1);
    splitter->addWidget(m_stack);
    splitter->addWidget(m_web->devToolsView());
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);

    m_stack->setObjectName(QStringLiteral("MarkdownPreviewStack"));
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
                }
            });

    m_qmlPreview->setObjectName(
        QStringLiteral("QmlMarkdownPreview"));
    m_qmlPreview->setResizeMode(
        QQuickWidget::SizeRootObjectToView);
    m_qmlPreview->setClearColor(Qt::transparent);
    m_qmlPreview->rootContext()->setContextProperty(
        QStringLiteral("markdownEditor"), qmlContext);
    m_qmlPreview->setSource(QUrl(
        QStringLiteral(
            "qrc:/markdown-editor/qml/MarkdownPreview.qml")));
    m_qmlPreview->installEventFilter(this);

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
    m_stack->addWidget(m_web->view());
    m_stack->addWidget(m_qmlPreview);
    m_stack->addWidget(m_noticePage);
    m_stack->setCurrentWidget(m_textPreview);

    connect(m_web, &WebPreviewController::currentHeadingChanged,
            this, &PreviewCoordinator::currentHeadingChanged);
    connect(m_web, &WebPreviewController::taskToggleRequested,
            this, &PreviewCoordinator::taskToggleRequested);
    connect(m_web, &WebPreviewController::mermaidExportRequested,
            this, &PreviewCoordinator::mermaidExportRequested);
    connect(m_web, &WebPreviewController::shellLoading,
            this, [this] {
                if (m_backend
                    == MarkdownRenderer::Backend::WebEngine) {
                    showNotice(tr(
                        "<h3 style=\"color:%1;margin:0 0 10px 0;\">"
                        "正在准备 WebEngine 预览</h3>"
                        "<p style=\"margin:0;\">"
                        "正文加载完成后会立即显示。</p>")
                        .arg(m_style.accent.name()));
                }
            });
    connect(m_web, &WebPreviewController::ready, this, [this] {
        if (m_backend == MarkdownRenderer::Backend::WebEngine) {
            m_stack->setCurrentWidget(m_web->view());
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
    m_backend = backend;
    if (backend != MarkdownRenderer::Backend::WebEngine) {
        m_web->showDevTools(false);
    }
}

MarkdownRenderer::Backend PreviewCoordinator::backend() const
{
    return m_backend;
}

void PreviewCoordinator::render(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options,
    const PreviewStyle& style,
    qreal scrollRatio)
{
    m_renderOptions = options;
    m_style = style;
    switch (m_backend) {
    case MarkdownRenderer::Backend::QtMarkdown: {
        m_stack->setCurrentWidget(m_textPreview);
        m_textPreview->document()->setDocumentMargin(16);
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
        m_stack->setCurrentWidget(m_web->view());
        m_web->renderMarkdown(markdown, options);
        m_web->setScrollRatio(scrollRatio);
        break;
    case MarkdownRenderer::Backend::QmlNative: {
        m_stack->setCurrentWidget(m_qmlPreview);
        const QString html =
            m_runtime->renderHtml(markdown, options);
        if (QQuickItem* root = m_qmlPreview->rootObject()) {
            m_qmlHtml = PreviewDocumentBuilder::qmlFragment(
                PreviewDocumentBuilder::injectHeadingAnchors(html),
                m_qmlPreview->width());
            root->setProperty("html", m_qmlHtml);
            root->setProperty("darkTheme", style.darkTheme);
            root->setProperty("backgroundColor", style.surface);
            root->setProperty("foregroundColor", style.text);
            root->setProperty("mutedColor", style.muted);
            root->setProperty("accentColor", style.accent);
            root->setProperty("selectionColor", style.selection);
            root->setProperty("sansFamily", style.sansFamily);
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

void PreviewCoordinator::startFastPreviewFromSource(
    const QString& markdown,
    bool autoAppend,
    const MarkdownRenderer::RenderOptions& options)
{
    m_web->startFastPreviewFromSource(
        markdown, autoAppend, options);
}

void PreviewCoordinator::setScrollRatio(qreal ratio)
{
    if (m_backend == MarkdownRenderer::Backend::WebEngine) {
        m_web->setScrollRatio(ratio);
        return;
    }
    if (m_backend == MarkdownRenderer::Backend::QmlNative) {
        if (QQuickItem* root = m_qmlPreview->rootObject()) {
            root->setProperty("scrollRatio", ratio);
            root->setProperty(
                "scrollSerial", ++m_qmlScrollSerial);
        }
        return;
    }
    QScrollBar* bar = m_textPreview->verticalScrollBar();
    bar->setValue(qRound(ratio * bar->maximum()));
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
        m_web->scrollToHeading(headingIndex);
        return;
    }
    if (m_backend == MarkdownRenderer::Backend::QmlNative) {
        QQuickItem* root = m_qmlPreview->rootObject();
        QObject* content = root
            ? root->findChild<QObject*>(
                  QStringLiteral("markdownContent"))
            : nullptr;
        auto* textDocument = content
            ? qvariant_cast<QQuickTextDocument*>(
                  content->property("textDocument"))
            : nullptr;
        if (textDocument) {
            int position = -1;
            int outlineIndex = 0;
            for (QTextBlock block =
                     textDocument->textDocument()->begin();
                 block.isValid(); block = block.next()) {
                const bool heading =
                    block.blockFormat().headingLevel() > 0;
                const bool titleMatch =
                    outlineIndex < allHeadings.size()
                    && block.text().trimmed()
                        == allHeadings.at(outlineIndex);
                if (!heading && !titleMatch) {
                    continue;
                }
                if (outlineIndex == headingIndex) {
                    position = block.position();
                    break;
                }
                ++outlineIndex;
            }
            if (position >= 0) {
                QRectF target;
                const bool measured = content
                    && QMetaObject::invokeMethod(
                        content, "positionToRectangle",
                        Q_RETURN_ARG(QRectF, target),
                        Q_ARG(int, position));
                if (measured && root) {
                    if (QQuickItem* viewport =
                            root->findChild<QQuickItem*>(
                                QStringLiteral("markdownViewport"))) {
                        const qreal maximum = qMax<qreal>(
                            0,
                            viewport->property("contentHeight").toReal()
                                - viewport->height());
                        viewport->setProperty(
                            "contentY",
                            qBound<qreal>(
                                0, target.top() - 8, maximum));
                        return;
                    }
                }
            }
        }
        QString plain = QTextDocumentFragment::fromHtml(
            m_qmlHtml).toPlainText();
        int searchFrom = 0;
        int position = -1;
        for (int index = 0; index <= headingIndex
             && index < allHeadings.size(); ++index) {
            const QString text = allHeadings.at(index);
            int found = plain.indexOf(text, searchFrom);
            if (found < 0 && !text.isEmpty()) {
                found = plain.indexOf(text);
            }
            if (index == headingIndex) {
                position = found;
            } else if (found >= 0) {
                searchFrom = found + text.size();
            }
        }
        if (position >= 0 && root) {
            root->setProperty("jumpPosition", position);
            root->setProperty(
                "jumpSerial", ++m_qmlJumpSerial);
        }
        return;
    }
    m_textPreview->scrollToAnchor(
        QStringLiteral("md-heading-%1").arg(headingIndex));
}

void PreviewCoordinator::applyStyle(const PreviewStyle& style)
{
    m_style = style;
    m_noticeLabel->setStyleSheet(
        QStringLiteral(
            "QLabel#MarkdownPreviewNoticeLabel{"
            "color:%1;background:transparent;"
            "font-family:'%2';font-size:%3;line-height:1.7;}")
            .arg(style.text.name(),
                 style.sansFamily, style.bodySize));
    m_web->setBackground(style.surface);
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

void PreviewCoordinator::showDevTools(
    bool visible)
{
    m_web->showDevTools(visible);
    if (auto* splitter = qobject_cast<QSplitter*>(m_root)) {
        const int availableHeight =
            qMax(480, splitter->height());
        const int devToolsHeight =
            qMax(220, availableHeight / 3);
        splitter->setSizes(
            {availableHeight - devToolsHeight,
             devToolsHeight});
    }
}

bool PreviewCoordinator::isFastMode() const
{
    return m_web->isFastMode();
}

int PreviewCoordinator::fastRenderedCount() const
{
    return m_web->fastRenderedCount();
}

bool PreviewCoordinator::eventFilter(
    QObject* watched, QEvent* event)
{
    if (watched == m_qmlPreview && event->type() == QEvent::Resize
        && m_backend == MarkdownRenderer::Backend::QmlNative) {
        emit qmlResizeRenderRequested();
    }
    return QObject::eventFilter(watched, event);
}
