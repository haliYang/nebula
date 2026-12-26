#include "MarkdownEditorWindow.h"

#include "HeadingTreeWidget.h"
#include "MarkdownTextEdit.h"
#include "document/DocumentLimits.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentTypes.h"
#include "document/StructuredSourceFormatter.h"
#include "editor/LiveEditorController.h"
#include "preview/PreviewCoordinator.h"
#include "preview/PreviewThemeStyle.h"
#include "ui/EditorThemeStyle.h"
#include "ui/EditorViewActions.h"
#include "ui/FormattingToolBar.h"

#include <nebula/relationship_graph/RelationshipGraph.h>

#include <QAction>
#include <QBuffer>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QInputDialog>
#include <QLineEdit>
#include <QSettings>
#include <QScrollBar>
#include <QStandardPaths>
#include <QDockWidget>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QUuid>

void MarkdownEditorWindow::insertClipboardImage(
    const QImage& image)
{
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab
        || activeTab->type != DocumentTabType::Markdown
        || m_editor->isReadOnly()
        || image.isNull()) {
        return;
    }

    QImage normalized = image;
    constexpr int maximumDimension = 2048;
    if (normalized.width() > maximumDimension
        || normalized.height() > maximumDimension) {
        normalized = normalized.scaled(
            maximumDimension,
            maximumDimension,
            Qt::KeepAspectRatio,
            Qt::SmoothTransformation);
    }

    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly)
        || !normalized.save(&buffer, "PNG")) {
        showStatusMessage(
            tr("无法编码剪贴板图片"), 3000);
        return;
    }

    QString destination;
    QString markdownTarget;
    bool usedCache = false;
    const QString documentPath =
        m_documentWorkspace->currentFilePath();
    if (!documentPath.isEmpty()) {
        const QFileInfo documentInfo(documentPath);
        const QString assetDirectory =
            QDir(documentInfo.absolutePath()).filePath(
                documentInfo.completeBaseName()
                + QStringLiteral(".assets"));
        QDir().mkpath(assetDirectory);
        const QString stem =
            QStringLiteral("clipboard-%1-%2")
                .arg(
                    QDateTime::currentDateTime().toString(
                        QStringLiteral("yyyyMMdd-HHmmss")),
                    QUuid::createUuid().toString(
                        QUuid::WithoutBraces).left(8));
        destination = QDir(assetDirectory).filePath(
            stem + QStringLiteral(".png"));
        if (normalized.save(destination, "PNG")) {
            markdownTarget =
                QDir(documentInfo.absolutePath())
                    .relativeFilePath(destination)
                    .replace(QLatin1Char('\\'), QLatin1Char('/'));
        }
    }

    constexpr int inlineLimit = 192 * 1024;
    if (markdownTarget.isEmpty() && png.size() <= inlineLimit) {
        markdownTarget =
            QStringLiteral("data:image/png;base64,%1")
                .arg(QString::fromLatin1(png.toBase64()));
    }
    if (markdownTarget.isEmpty()) {
        const QString cacheDirectory =
            QStandardPaths::writableLocation(
                QStandardPaths::AppDataLocation)
            + QStringLiteral("/clipboard-assets");
        QDir().mkpath(cacheDirectory);
        destination = QDir(cacheDirectory).filePath(
            QStringLiteral("clipboard-%1-%2.png")
                .arg(
                    QDateTime::currentDateTime().toString(
                        QStringLiteral("yyyyMMdd-HHmmss")),
                    QUuid::createUuid().toString(
                        QUuid::WithoutBraces).left(8)));
        if (normalized.save(destination, "PNG")) {
            usedCache = true;
            markdownTarget =
                QDir::fromNativeSeparators(destination);
        } else {
            markdownTarget =
                QStringLiteral("data:image/png;base64,%1")
                    .arg(QString::fromLatin1(png.toBase64()));
        }
    }

    const QString markdown =
        QStringLiteral("![剪贴板图片](<%1>)")
            .arg(markdownTarget);
    if (m_activeView == DocumentView::Primary
        && m_layoutMode == LayoutMode::Live && m_liveEditor) {
        m_liveEditor->applyCommand(
            QStringLiteral("image"), markdown);
    } else {
        MarkdownTextEdit* editor = activeTextEditor();
        if (!editor) {
            return;
        }
        QTextCursor cursor = editor->textCursor();
        cursor.beginEditBlock();
        const QString currentLine =
            cursor.block().text().left(
                cursor.positionInBlock()).trimmed();
        if (!currentLine.isEmpty()) {
            cursor.insertText(QStringLiteral("\n\n"));
        }
        cursor.insertText(markdown + QStringLiteral("\n\n"));
        cursor.endEditBlock();
        editor->setTextCursor(cursor);
        editor->setFocus();
        schedulePreview();
    }
    showStatusMessage(
        usedCache
            ? tr("剪贴板图片已缓存并插入：%1")
                  .arg(QDir::toNativeSeparators(destination))
            : tr("剪贴板图片已插入文档"),
        3000);
}

void MarkdownEditorWindow::updateHeadingOutline()
{
    m_largeOutlinePlaceholderShown = false;
    const DocumentTab* activeTab = activeDocumentTab();
    const MarkdownTextEdit* activeEditor =
        activeTextEditor();
    const QVector<MarkdownOutline::Entry> entries =
        activeTab && activeTab->type == DocumentTabType::Markdown
            && activeEditor
        ? MarkdownOutline::parse(
              activeEditor->toPlainText(), tr("未命名标题"))
        : QVector<MarkdownOutline::Entry>();

    bool unchanged = entries.size() == m_outlineEntries.size();
    for (int index = 0; unchanged && index < entries.size(); ++index) {
        unchanged = entries.at(index) == m_outlineEntries.at(index);
    }
    if (unchanged && !m_outlineNeedsRefresh) {
        return;
    }
    m_outlineNeedsRefresh = false;
    m_outlineEntries = entries;
    if (!m_outlineTree) {
        return;
    }

    const QSignalBlocker blocker(m_outlineTree);
    m_outlineTree->clear();
    QVector<QPair<int, QTreeWidgetItem*>> parents;
    for (const MarkdownOutline::Entry& entry : m_outlineEntries) {
        while (!parents.isEmpty()
               && parents.last().first >= entry.level) {
            parents.removeLast();
        }
        auto* item = new QTreeWidgetItem;
        item->setText(0, entry.text);
        item->setData(
            0, MarkdownHeadingItem::LineRole, entry.line);
        item->setData(
            0, MarkdownHeadingItem::IndexRole, entry.index);
        item->setData(
            0, MarkdownHeadingItem::LevelRole, entry.level);
        item->setToolTip(
            0, tr("%1\n第 %2 行").arg(entry.text).arg(entry.line + 1));
        if (parents.isEmpty()) {
            m_outlineTree->addTopLevelItem(item);
        } else {
            parents.last().second->addChild(item);
        }
        item->setExpanded(true);
        parents.append({entry.level, item});
    }
    if (m_outlineEntries.isEmpty()) {
        auto* empty = new QTreeWidgetItem(m_outlineTree);
        empty->setText(
            0,
            activeTab && activeTab->type == DocumentTabType::Markdown
                ? tr("当前文档没有标题")
                : tr("当前文档类型不提供 Markdown 大纲"));
        empty->setFlags(Qt::NoItemFlags);
    }
    m_outlineTree->expandAll();
}

void MarkdownEditorWindow::refreshActiveViewInformationDocks()
{
    if (m_outlineTimer) {
        m_outlineTimer->stop();
    }
    m_outlineEntries.clear();
    m_outlineNeedsRefresh = true;
    if (m_outlineTree
        && m_outlineDock
        && m_outlineDock->isVisible()) {
        updateHeadingOutline();
    }
    scheduleLinkRelations();
}

void MarkdownEditorWindow::jumpToHeading(QTreeWidgetItem* item)
{
    if (!item
        || !item->data(
                0, MarkdownHeadingItem::IndexRole).isValid()) {
        return;
    }
    const int line = item->data(
        0, MarkdownHeadingItem::LineRole).toInt();
    const int headingIndex = item->data(
        0, MarkdownHeadingItem::IndexRole).toInt();
    const QString heading = item->text(0);

    MarkdownTextEdit* editor = activeTextEditor();
    const QTextBlock block = editor
        ? editor->document()->findBlockByNumber(line)
        : QTextBlock();
    if (editor && block.isValid()) {
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::StartOfBlock);
        editor->setTextCursor(cursor);
        editor->centerCursor();
        editor->setFocus();
    }
    jumpPreviewToHeading(headingIndex, heading);
    if (m_activeView == DocumentView::Primary
        && m_layoutMode == LayoutMode::Live
        && ensureLiveEditor() && m_liveEditor) {
        m_liveEditor->scrollToSourceLine(
            line + 1, m_editor->blockCount());
        m_liveEditor->focus();
    }
    showStatusMessage(
        tr("已定位到：%1").arg(heading), 1800);
}

void MarkdownEditorWindow::jumpPreviewToHeading(
    int headingIndex, const QString& title)
{
    QStringList headings;
    headings.reserve(m_outlineEntries.size());
    for (const MarkdownOutline::Entry& entry : m_outlineEntries) {
        headings.append(entry.text);
    }
    PreviewCoordinator* preview =
        m_activeView == DocumentView::Secondary
            ? m_secondaryPreviewCoordinator
            : m_previewCoordinator;
    if (!preview) {
        return;
    }
    preview->scrollToHeading(
        headingIndex, title, headings);
}

void MarkdownEditorWindow::syncPreviewScrollFromEditor()
{
    if (!m_editor) {
        return;
    }
    QScrollBar* editorScrollBar = m_editor->verticalScrollBar();
    const int maximum = editorScrollBar->maximum();
    const qreal ratio = maximum > 0
        ? qBound(
              0.0,
              static_cast<qreal>(editorScrollBar->value()) / maximum,
              1.0)
        : 0.0;
    if (m_documentWorkspace->currentIndex() >= 0) {
        if (DocumentTab* tab = m_documentWorkspace->at(
                m_documentWorkspace->currentIndex())) {
            tab->previewScrollRatio = ratio;
        }
    }
    m_previewCoordinator->setScrollRatio(ratio);
}

void MarkdownEditorWindow::syncLiveEditorFromSource()
{
    if (!m_liveEditor) {
        return;
    }
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab
        || activeTab->type != DocumentTabType::Markdown) {
        return;
    }
    m_liveEditor->setDocument(
        QString::number(activeTab->id),
        m_editor->toPlainText(),
        renderOptions().baseUrl,
        EditorThemeStyle::loadPalette().liveEditorTheme());
    if (m_liveEditor->isReady()) {
        m_liveEditor->focus();
    }
}

void MarkdownEditorWindow::handleLiveEditorText(
    const QString& stateId, const QString& text)
{
    if (m_switchingDocument) {
        return;
    }
    int tabIndex = -1;
    for (int index = 0;
         index < m_documentWorkspace->count(); ++index) {
        if (QString::number(
                m_documentWorkspace->at(index)->id) == stateId) {
            tabIndex = index;
            break;
        }
    }
    DocumentTab* tab = m_documentWorkspace->at(tabIndex);
    if (!tab || tab->type != DocumentTabType::Markdown
        || !tab->document
        || tab->document->toPlainText() == text) {
        return;
    }

    const QSignalBlocker editorBlocker(m_editor);
    const QSignalBlocker documentBlocker(tab->document);
    tab->document->setPlainText(text);
    tab->dirty = true;
    syncLiveSelectionToSource();
    if (tabIndex == m_documentWorkspace->currentIndex()) {
        m_documentWorkspace->setCurrentDirty(true);
        m_previewStale = true;
        m_outlineNeedsRefresh = true;
        updateWindowTitle();
        updateDocumentStatus();
    }
    m_documentTabsController->updateTab(tabIndex);
    if (tabIndex == m_documentWorkspace->currentIndex()
        && m_outlineDock && m_outlineDock->isVisible()
        && m_outlineTimer) {
        m_outlineTimer->start(350);
    }
    if (m_layoutMode == LayoutMode::Live
        && !m_liveSizeFallbackPending
        && text.size()
            > DocumentLimits::ChunkedLoadCharacters) {
        m_liveSizeFallbackPending = true;
        QTimer::singleShot(0, this, [this] {
            if (m_layoutMode == LayoutMode::Live
                && m_documentWorkspace->currentIndex() >= 0) {
                const DocumentTab* current =
                    m_documentWorkspace->at(
                        m_documentWorkspace->currentIndex());
                if (current && current->document
                    && current->document->characterCount() - 1
                        > DocumentLimits::ChunkedLoadCharacters) {
                    applyLayoutMode(LayoutMode::Split);
                    showStatusMessage(
                        tr("文档超过 50 万字符，已回退到分屏模式以保持流畅。"),
                        5000);
                }
            }
            m_liveSizeFallbackPending = false;
        });
    }
}

void MarkdownEditorWindow::syncLiveSelectionToSource()
{
    if (!m_editor || !m_documentWorkspace
        || m_documentWorkspace->currentIndex() < 0) {
        return;
    }
    DocumentTab* tab = m_documentWorkspace->at(
        m_documentWorkspace->currentIndex());
    if (!tab || !tab->document
        || tab->type != DocumentTabType::Markdown) {
        return;
    }
    const int maximum = qMax(
        0, tab->document->characterCount() - 1);
    const int anchor = qBound(
        0, m_liveSelectionAnchor, maximum);
    const int head = qBound(
        0, m_liveSelectionHead, maximum);
    QTextCursor cursor(tab->document);
    cursor.setPosition(anchor);
    cursor.setPosition(
        head, QTextCursor::KeepAnchor);
    const QSignalBlocker blocker(m_editor);
    m_editor->setTextCursor(cursor);
    tab->cursorPosition = head;
}

bool MarkdownEditorWindow::handleLiveFormattingCommand(
    FormattingCommand command, const QVariant& argument)
{
    if (m_layoutMode != LayoutMode::Live || !m_liveEditor) {
        return false;
    }
    const auto send = [this](
                          const QString& name,
                          const QVariant& value = QVariant()) {
        m_liveEditor->applyCommand(name, value);
        return true;
    };
    switch (command) {
    case FormattingCommand::Undo:
        return send(QStringLiteral("undo"));
    case FormattingCommand::Redo:
        return send(QStringLiteral("redo"));
    case FormattingCommand::Bold:
        return send(QStringLiteral("bold"));
    case FormattingCommand::Italic:
        return send(QStringLiteral("italic"));
    case FormattingCommand::Strike:
        return send(QStringLiteral("strike"));
    case FormattingCommand::InlineCode:
        return send(QStringLiteral("inlineCode"));
    case FormattingCommand::Highlight:
        return send(QStringLiteral("highlight"));
    case FormattingCommand::Link: {
        bool accepted = false;
        const QString url = QInputDialog::getText(
            this, tr("插入链接"), tr("链接地址："),
            QLineEdit::Normal, QStringLiteral("https://"),
            &accepted).trimmed();
        if (accepted && !url.isEmpty()) {
            send(QStringLiteral("link"), url);
        }
        return true;
    }
    case FormattingCommand::WikiLink: {
        bool accepted = false;
        const QString target = QInputDialog::getText(
            this, tr("插入双链"),
            tr("知识库笔记名称（可包含 #标题，使用 | 设置显示名）："),
            QLineEdit::Normal, QString(), &accepted).trimmed();
        if (accepted && !target.isEmpty()) {
            send(QStringLiteral("wikiLink"), target);
        }
        return true;
    }
    case FormattingCommand::Image: {
        const QString documentPath =
            m_documentWorkspace->currentFilePath();
        const QString startDirectory = documentPath.isEmpty()
            ? QStandardPaths::writableLocation(
                  QStandardPaths::PicturesLocation)
            : QFileInfo(documentPath).absolutePath();
        const QString imagePath = QFileDialog::getOpenFileName(
            this, tr("插入本地图片"), startDirectory,
            tr("图片文件 (*.png *.jpg *.jpeg *.gif *.bmp *.webp *.svg);;所有文件 (*)"));
        if (imagePath.isEmpty()) {
            return true;
        }
        QString alt = QFileInfo(imagePath).completeBaseName();
        alt.replace(QLatin1Char('['), QStringLiteral("\\["));
        alt.replace(QLatin1Char(']'), QStringLiteral("\\]"));
        QString source;
        if (documentPath.isEmpty()) {
            source = QUrl::fromLocalFile(
                QFileInfo(imagePath).absoluteFilePath())
                .toString(QUrl::FullyEncoded);
        } else {
            source = QDir(QFileInfo(documentPath).absolutePath())
                .relativeFilePath(
                    QFileInfo(imagePath).absoluteFilePath());
            source = QDir::fromNativeSeparators(source);
        }
        if (source.contains(QLatin1Char(' '))
            || source.contains(QLatin1Char('('))
            || source.contains(QLatin1Char(')'))) {
            source = QLatin1Char('<') + source
                + QLatin1Char('>');
        }
        send(
            QStringLiteral("image"),
            QStringLiteral("![%1](%2)").arg(alt, source));
        showStatusMessage(
            tr("已插入图片：%1").arg(alt), 2500);
        return true;
    }
    case FormattingCommand::Heading:
        return send(
            QStringLiteral("heading"),
            qBound(1, argument.toInt(), 6));
    case FormattingCommand::Quote:
        return send(QStringLiteral("quote"));
    case FormattingCommand::BulletList:
        return send(QStringLiteral("bulletList"));
    case FormattingCommand::OrderedList:
        return send(QStringLiteral("orderedList"));
    case FormattingCommand::TaskList:
        return send(QStringLiteral("taskList"));
    case FormattingCommand::CodeBlock:
        return send(QStringLiteral("codeBlock"));
    case FormattingCommand::Table:
        return send(QStringLiteral("table"));
    case FormattingCommand::HorizontalRule:
        return send(QStringLiteral("horizontalRule"));
    case FormattingCommand::AiDocument:
        return false;
    }
    return false;
}

void MarkdownEditorWindow::renderPreview()
{
    m_renderTimer->stop();
    m_largePreviewPlaceholderShown = false;
    if (m_outlineNeedsRefresh && m_outlineDock
        && m_outlineDock->isVisible()) {
        m_outlineTimer->start(0);
    }
    if (!isPreviewVisible()) {
        m_previewStale = true;
        return;
    }
    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (!activeTab) {
        m_previewStale = true;
        return;
    }
    const QString markdown = activeTab->document
        ? activeTab->document->toPlainText()
        : m_editor->toPlainText();
    const DocumentTabType activeType =
        activeTab ? activeTab->type : DocumentTabType::Markdown;
    PreviewContentType previewType =
        PreviewContentType::Markdown;
    if (activeType == DocumentTabType::Html) {
        previewType = PreviewContentType::Html;
    } else if (activeType == DocumentTabType::Pdf) {
        previewType = PreviewContentType::Pdf;
    } else if (activeType == DocumentTabType::Image) {
        previewType = PreviewContentType::Image;
    } else if (activeType == DocumentTabType::Video) {
        previewType = PreviewContentType::Video;
    } else if (DocumentTypes::isStructuredSource(activeType)) {
        previewType = PreviewContentType::StructuredSource;
    } else if (activeType == DocumentTabType::Text) {
        previewType = PreviewContentType::Text;
    }
    if (DocumentTypes::isStructuredSource(activeType)) {
        const StructuredSourceAnalysis analysis =
            StructuredSourceFormatter::analyze(
                activeType, markdown);
        const bool json = DocumentTypes::isJson(activeType);
        m_previewCoordinator->renderStructuredSource(
            analysis.preview,
            json ? QStringLiteral("json")
                 : QStringLiteral("xml"),
            analysis.diagnostic,
            analysis.valid,
            PreviewThemeStyle::load(m_darkTheme));
        m_previewStale = false;
        setRendererStatus(
            tr("%1 · %2")
                .arg(
                    json ? QStringLiteral("JSON")
                         : QStringLiteral("XML"),
                    analysis.valid ? tr("有效")
                                   : tr("语法错误")),
            analysis.diagnostic);
        return;
    }
    if (activeType == DocumentTabType::Pdf) {
        m_previewCoordinator->renderPdf(
            QUrl::fromLocalFile(activeTab->filePath),
            PreviewThemeStyle::load(m_darkTheme));
        m_previewStale = false;
        setRendererStatus(
            tr("PDF + WebEngine"),
            tr("当前后端：WebEngine 内置 PDF 查看器"));
        return;
    }
    if (activeType == DocumentTabType::Image) {
        m_previewCoordinator->renderImage(
            QUrl::fromLocalFile(activeTab->filePath),
            QFileInfo(activeTab->filePath).fileName(),
            PreviewThemeStyle::load(m_darkTheme));
        m_previewStale = false;
        setRendererStatus(
            tr("图片查看器"),
            tr("当前后端：QML 图片查看器"));
        return;
    }
    if (activeType == DocumentTabType::Video) {
        m_previewCoordinator->renderVideo(
            QUrl::fromLocalFile(activeTab->filePath),
            QFileInfo(activeTab->filePath).fileName(),
            PreviewThemeStyle::load(m_darkTheme));
        m_previewStale = false;
        setRendererStatus(
            tr("视频播放器"),
            tr("当前后端：Qt Multimedia"));
        return;
    }
    const qreal scrollRatio = activeTab
        ? qBound<qreal>(
              0.0, activeTab->previewScrollRatio, 1.0)
        : 0.0;
    const QString previewMarkdown =
        previewType == PreviewContentType::Markdown
        ? Nebula::RelationshipGraph::WikiLink::
              renderAsMarkdownLinks(markdown)
        : markdown;
    const PreviewStyle previewStyle =
        PreviewThemeStyle::load(m_darkTheme);
    if (!m_startupPresentationComplete
        && m_startupWebEngineFallback
        && previewType == PreviewContentType::Markdown
        && m_previewCoordinator->backend()
            == MarkdownRenderer::Backend::WebEngine) {
        m_startupWebEngineUpgradePending = true;
        m_previewCoordinator->renderRichTextFallback(
            previewMarkdown, renderOptions(),
            previewStyle, scrollRatio);
        m_previewStale = false;
        setRendererStatus(
            tr("md4c + Qt · 正在准备 WebEngine"),
            tr("已先显示轻量预览，WebEngine 随后完成切换"));
        return;
    }
    m_previewCoordinator->render(
        previewMarkdown, renderOptions(),
        previewStyle, scrollRatio,
        previewType);
    m_previewStale = false;

    QString backendName;
    if (activeType == DocumentTabType::Html) {
        backendName = tr("HTML + WebEngine");
    } else if (activeType == DocumentTabType::Text) {
        backendName = tr("纯文本");
    } else {
        switch (m_previewCoordinator->backend()) {
        case MarkdownRenderer::Backend::QtMarkdown:
            backendName = tr("Qt 原生");
            break;
        case MarkdownRenderer::Backend::WebEngine:
            backendName =
                m_previewCoordinator->isFastMode()
                ? tr("md4c + WebEngine（快速）")
                : tr("md4c + WebEngine");
            break;
        case MarkdownRenderer::Backend::QmlNative:
            backendName = tr("QML 增强");
            break;
        case MarkdownRenderer::Backend::Md4c:
        default:
            backendName = tr("md4c + Qt");
            break;
        }
    }
    setRendererStatus(
        activeType == DocumentTabType::Markdown
            ? tr("Markdown: %1").arg(backendName)
            : backendName,
        tr("当前后端：%1").arg(backendName));
}

void MarkdownEditorWindow::applyRenderBackend(
    MarkdownRenderer::Backend backend)
{
#ifdef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
    if (backend == MarkdownRenderer::Backend::WebEngine
        || backend == MarkdownRenderer::Backend::QmlNative) {
        backend = MarkdownRenderer::Backend::Md4c;
    }
#endif
    const QString backendId =
        MarkdownRenderer::backendId(backend);
    if (m_aiConfig.markdownRenderer != backendId) {
        m_aiConfig.markdownRenderer = backendId;
        QSettings settings(
            QStringLiteral("Nebula"),
            QStringLiteral("Nebula Chat"));
        settings.beginGroup(QStringLiteral("api"));
        settings.setValue(
            QStringLiteral("markdownRenderer"), backendId);
        settings.endGroup();
        settings.sync();
    }

    const DocumentTab* primaryTab =
        documentTabForView(DocumentView::Primary);
    const DocumentTab* secondaryTab =
        documentTabForView(DocumentView::Secondary);
    const bool primaryWebDocument =
        primaryTab
        && DocumentTypes::usesWebEngineBrowser(primaryTab->type);
    const bool secondaryWebDocument =
        secondaryTab
        && DocumentTypes::usesWebEngineBrowser(secondaryTab->type);
    m_previewCoordinator->setBackend(backend);
    if (m_secondaryPreviewCoordinator) {
        m_secondaryPreviewCoordinator->setBackend(backend);
    }
    MarkdownRenderer::setActiveBackend(backend);
    if (backend != MarkdownRenderer::Backend::WebEngine) {
        if (!primaryWebDocument) {
            m_previewCoordinator->showDevTools(false);
            m_primaryDevToolsVisible = false;
        }
        if (!secondaryWebDocument
            && m_secondaryPreviewCoordinator) {
            m_secondaryPreviewCoordinator->showDevTools(
                false);
            m_secondaryDevToolsVisible = false;
        }
        syncDevToolsActionState();
    }

    m_viewActions->setRenderBackend(static_cast<int>(backend));
    m_previewStale = true;
    if (isPreviewVisible()) {
        renderPreview();
    }
    if (isSecondaryPreviewVisible()) {
        m_secondaryPreviewStale = true;
        renderSecondaryPreview();
    }
}

void MarkdownEditorWindow::toggleWebEngineDevTools(
    DocumentView view, bool visible)
{
    const DocumentTab* activeTab =
        documentTabForView(view);
    PreviewCoordinator* coordinator =
        view == DocumentView::Secondary
        ? m_secondaryPreviewCoordinator
        : m_previewCoordinator;
    bool& visibleState =
        view == DocumentView::Secondary
        ? m_secondaryDevToolsVisible
        : m_primaryDevToolsVisible;
    if (!coordinator) {
        visibleState = false;
        syncDevToolsActionState();
        return;
    }
    const bool webDocument =
        activeTab
        && DocumentTypes::usesWebEngineBrowser(activeTab->type);
    const bool markdownWebDocument =
        activeTab && activeTab->type == DocumentTabType::Markdown
        && coordinator->backend()
            == MarkdownRenderer::Backend::WebEngine;
    if (!webDocument && !markdownWebDocument) {
        visibleState = false;
        syncDevToolsActionState();
        showStatusMessage(
            activeTab && activeTab->type == DocumentTabType::Markdown
                ? tr("请先切换到“md4c + WebEngine”渲染模式，"
                     "再按 F12 打开开发者工具。")
                : tr("当前文档类型不支持 WebEngine 开发者工具。"),
            3000);
        return;
    }
    coordinator->showDevTools(visible);
    visibleState = visible;
    syncDevToolsActionState();
    if (visible) {
        showStatusMessage(
            view == DocumentView::Secondary
                ? tr("已在右侧预览区下方显示 WebEngine 开发者工具")
                : tr("已在左侧预览区下方显示 WebEngine 开发者工具"),
            2500);
    } else {
        showStatusMessage(
            tr("已隐藏 WebEngine 开发者工具"), 2000);
    }
}

void MarkdownEditorWindow::syncDevToolsActionState()
{
    if (!m_devToolsAction) {
        return;
    }
    const bool visible =
        m_activeView == DocumentView::Secondary
        ? m_secondaryDevToolsVisible
        : m_primaryDevToolsVisible;
    const QSignalBlocker blocker(m_devToolsAction);
    m_devToolsAction->setChecked(visible);
}

MarkdownRenderer::RenderOptions MarkdownEditorWindow::renderOptions() const
{
    MarkdownRenderer::RenderOptions options;
    options.imagePolicy =
        MarkdownRenderer::ImagePolicy::AllowLocalFilesAndData;
    // 预览保留源码中的单行换行，避免多行内容被折叠为一行。
    options.preserveLineBreaks = true;
    const DocumentTab* activeTab =
        activeDocumentTab();
    const QFileInfo sourceFile(
        activeTab ? activeTab->filePath : QString());
    const QString baseDirectory = sourceFile.absolutePath().isEmpty()
        ? QCoreApplication::applicationDirPath()
        : sourceFile.absolutePath();
    options.baseUrl = QUrl::fromLocalFile(
        QDir(baseDirectory).absolutePath() + QLatin1Char('/'));
    return options;
}
