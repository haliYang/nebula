#include "MarkdownEditorWindow.h"

#include "MarkdownTextEdit.h"
#include "document/DocumentLimits.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentTypes.h"
#include "export/MarkdownExportService.h"
#include <nebula/docx_export/DocxExporter.h>
#include "notebooks/NewNoteDialog.h"
#include "preview/PreviewCoordinator.h"
#include "ui/EditorThemeStyle.h"

#include <nebula/relationship_graph/RelationshipGraph.h>
#include <nebula/extensions/ExtensionRuntime.h>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDesktopServices>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabBar>
#include <QTextBlock>
#include <QToolButton>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextStream>
#include <QTimer>
#include <QUrl>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#endif

void MarkdownEditorWindow::exportMermaidSvg(
    const QString& svg, const QString& suggestedName)
{
    if (svg.trimmed().isEmpty()) {
        return;
    }
    QString directory = m_documentWorkspace->currentFilePath().isEmpty()
        ? QStandardPaths::writableLocation(
              QStandardPaths::DocumentsLocation)
        : QFileInfo(m_documentWorkspace->currentFilePath()).absolutePath();
    if (directory.isEmpty()) {
        directory = QDir::homePath();
    }
    QString fileName = QFileInfo(suggestedName).fileName();
    if (fileName.isEmpty()) {
        fileName = QStringLiteral("mermaid-diagram.svg");
    }
    if (QFileInfo(fileName).suffix().isEmpty()) {
        fileName += QStringLiteral(".svg");
    }
    const QString path = QFileDialog::getSaveFileName(
        this, tr("导出 Mermaid 图表"),
        QDir(directory).filePath(fileName),
        tr("SVG 图片 (*.svg)"));
    if (path.isEmpty()) {
        return;
    }
    m_exportService->exportMermaidSvg(svg, path);
}

QString MarkdownEditorWindow::exportFilePath(
    const QString& suffix) const
{
    const DocumentTab* activeTab =
        activeDocumentTab();
    return MarkdownExportService::exportFilePath(
        activeTab ? activeTab->filePath : QString(),
        suffix);
}

void MarkdownEditorWindow::exportHtml()
{
    QString path = QFileDialog::getSaveFileName(
        this, tr("导出 HTML"),
        exportFilePath(QStringLiteral("html")),
        tr("HTML 文件 (*.html);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".html");
    }
    exportCurrentDocumentToHtml(path);
}

bool MarkdownEditorWindow::exportCurrentDocumentToHtml(
    const QString& path)
{
    const MarkdownTextEdit* editor =
        activeTextEditor();
    if (path.isEmpty() || !editor) {
        return false;
    }
    return m_exportService->exportHtml(
        editor->toPlainText(), renderOptions(), path,
        EditorThemeStyle::loadPalette().surface);
}

bool MarkdownEditorWindow::exportCurrentDocumentToPdf(
    const QString& path)
{
    const MarkdownTextEdit* editor =
        activeTextEditor();
    if (path.isEmpty() || !editor) {
        return false;
    }
    return m_exportService->exportPdf(
        editor->toPlainText(), renderOptions(), path,
        EditorThemeStyle::loadPalette().surface);
}

void MarkdownEditorWindow::exportPdf()
{
    QString path = QFileDialog::getSaveFileName(
        this, tr("导出 PDF"),
        exportFilePath(QStringLiteral("pdf")),
        tr("PDF 文件 (*.pdf);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".pdf");
    }
    exportCurrentDocumentToPdf(path);
}

void MarkdownEditorWindow::exportWord()
{
    if (!m_docxExporter) {
        QMessageBox::warning(
            this, tr("Word 导出失败"),
            tr("Word 导出组件尚未初始化。"));
        return;
    }
    if (m_docxExporter->isRunning() || m_docxPreparing) {
        QMessageBox::information(
            this, tr("正在导出"),
            tr("请等待当前 Word 文档生成完成。"));
        return;
    }
    QString unavailableReason;
    if (!m_docxExporter->isAvailable(&unavailableReason)) {
        QMessageBox::warning(
            this, tr("Word 导出不可用"), unavailableReason);
        return;
    }

    QString path = QFileDialog::getSaveFileName(
        this, tr("导出 Word"),
        exportFilePath(QStringLiteral("docx")),
        tr("Word 文档 (*.docx);;所有文件 (*)"));
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path += QStringLiteral(".docx");
    }
    const DocumentTab* activeTab =
        activeDocumentTab();
    const MarkdownTextEdit* editor =
        activeTextEditor();
    if (!activeTab || !editor) {
        return;
    }
    const QString markdown = editor->toPlainText();
    const QString sourcePath =
        activeTab->filePath;
    m_docxPreparing = true;
    if (m_exportWordAction) {
        m_exportWordAction->setEnabled(false);
    }
    m_docxProgressDialog->setLabelText(
        tr("正在准备图表和公式...\n\n%1").arg(path));
    m_docxProgressDialog->show();
    const QPointer<MarkdownEditorWindow> guard(this);
    m_exportService->prepareMermaidDiagrams(
        markdown,
        renderOptions(),
        [guard, markdown, sourcePath, path](
            const QList<PreparedMermaidDiagram>& preparedDiagrams,
            const QString& error) {
            if (!guard || !guard->m_docxPreparing) {
                return;
            }
            if (!error.isEmpty()) {
                guard->m_docxPreparing = false;
                guard->m_docxProgressDialog->hide();
                guard->updateDocumentStatus();
                QMessageBox::warning(
                    guard, tr("Word 导出失败"), error);
                return;
            }
            QList<Nebula::DocxExport::MermaidDiagram> diagrams;
            diagrams.reserve(preparedDiagrams.size());
            for (const PreparedMermaidDiagram& diagram : preparedDiagrams) {
                diagrams.append({
                    diagram.source,
                    diagram.pngBase64,
                });
            }
            guard->m_docxExporter->exportMarkdown(
                markdown,
                sourcePath,
                path,
                diagrams);
        });
}

void MarkdownEditorWindow::newDocument()
{
    if (qApp->property(
            "nebula.markdownEditor.nonInteractiveNewDocument").toBool()) {
        addDocumentTab(QString(), QString());
        m_editor->setFocus();
        showStatusMessage(tr("已新建标签页"), 2000);
        return;
    }

    QString name;
    DocumentTabType type = DocumentTabType::Markdown;
    if (!NewNoteDialog::getNoteInfo(
            this, &name, &type, tr("未命名"))) {
        return;
    }
    const QString title = QFileInfo(name).completeBaseName();
    addDocumentTab(
        DocumentTypes::defaultContent(type, title),
        QString(), name, true, type);
    m_editor->setFocus();
    showStatusMessage(
        tr("已新建%1").arg(DocumentTypes::label(type)), 2000);
}

bool MarkdownEditorWindow::saveDocument()
{
    const DocumentTab* activeTab = activeDocumentTab();
    if (!activeTab) {
        return false;
    }
    if (activeTab->filePath.isEmpty()) {
        return saveDocumentAs();
    }
    return writeDocument(activeTab->filePath);
}

bool MarkdownEditorWindow::saveDocumentAs()
{
    const DocumentTab* activeTab = activeDocumentTab();
    const DocumentTabType type = activeTab
        ? activeTab->type : DocumentTabType::Markdown;
    const QString extension = DocumentTypes::extension(type);
    QString suggested = activeTab
        ? activeTab->filePath : QString();
    if (suggested.isEmpty()) {
        const QString documents = QFileInfo(
            QStandardPaths::writableLocation(
                QStandardPaths::DocumentsLocation)).absoluteFilePath();
        suggested = documents + QStringLiteral("/未命名") + extension;
    }

    QString filePath = QFileDialog::getSaveFileName(
        this,
        tr("保存%1").arg(DocumentTypes::label(type)),
        suggested,
        tr("%1 (*%2);;%3")
            .arg(DocumentTypes::label(type), extension,
                 DocumentTypes::fileFilter()));
    if (filePath.isEmpty()) {
        return false;
    }
    if (QFileInfo(filePath).suffix().isEmpty()) {
        filePath += extension;
    }
    return writeDocument(filePath);
}

bool MarkdownEditorWindow::writeDocument(const QString& filePath)
{
    DocumentTab* activeTab = activeDocumentTab();
    MarkdownTextEdit* editor = activeTextEditor();
    if (!activeTab || !editor) {
        return false;
    }
    const int activeIndex =
        m_documentWorkspace->indexOf(activeTab);
    const bool primaryActive =
        activeIndex == m_documentWorkspace->currentIndex()
        && m_activeView == DocumentView::Primary;
    const QString content = editor->toPlainText();
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(
            this,
            tr("无法保存文件"),
            tr("文件无法写入：\n%1\n\n%2")
                .arg(QFileInfo(filePath).absoluteFilePath(), file.errorString()));
        return false;
    }

    QTextStream stream(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    stream.setCodec("UTF-8");
#else
    stream.setEncoding(QStringConverter::Utf8);
#endif
    stream << content;
    stream.flush();
    if (stream.status() != QTextStream::Ok || !file.commit()) {
        QMessageBox::warning(
            this, tr("保存失败"),
            tr("无法完成文件写入：%1").arg(file.errorString()));
        return false;
    }

    const QString absolutePath =
        QFileInfo(filePath).absoluteFilePath();
    activeTab->filePath = absolutePath;
    activeTab->savedContent = content;
    activeTab->title = QFileInfo(filePath).fileName();
    activeTab->dirty = false;
    if (primaryActive) {
        m_documentWorkspace->setCurrentFilePath(absolutePath);
        m_documentWorkspace->setCurrentSavedContent(content);
        m_documentWorkspace->setCurrentDirty(false);
    }
    m_documentTabsController->updateTab(activeIndex);
    const int secondaryIndex =
        secondaryTabIndexForId(activeTab->id);
    const int visibleSecondaryIndex =
        m_secondaryVisibleTabIds.indexOf(activeTab->id);
    if (secondaryIndex >= 0
        && visibleSecondaryIndex >= 0
        && m_secondaryTabs) {
        m_secondaryTabs->setTabText(
            visibleSecondaryIndex, activeTab->title);
        m_secondaryTabs->setTabToolTip(
            visibleSecondaryIndex,
            QDir::toNativeSeparators(absolutePath));
        DocumentTabsController::updateTabCloseButton(
            qobject_cast<QToolButton*>(
                m_secondaryTabs->tabButton(
                    visibleSecondaryIndex,
                    QTabBar::RightSide)),
            false);
    }
    updateWindowTitle();
    showStatusMessage(
        tr("已保存 %1").arg(QFileInfo(filePath).fileName()), 3000);
    return true;
}

void MarkdownEditorWindow::renameDocumentFile(int index)
{
    if (index < 0 || index >= m_documentWorkspace->count()) {
        return;
    }
    activateDocumentTabForCommand(index);
    DocumentTab* tab = m_documentWorkspace->at(index);
    if (!tab || tab->filePath.isEmpty()
        || !QFileInfo::exists(tab->filePath)) {
        QMessageBox::warning(
            this, tr("无法重命名"),
            tr("当前标签页没有可重命名的磁盘文件。"));
        return;
    }

    const QFileInfo sourceInfo(tab->filePath);
    bool accepted = false;
    const QString requestedName = QInputDialog::getText(
        this, tr("重命名文件"), tr("新文件名："),
        QLineEdit::Normal, sourceInfo.fileName(),
        &accepted).trimmed();
    if (!accepted || requestedName.isEmpty()) {
        return;
    }
    if (requestedName.contains(QLatin1Char('/'))
        || requestedName.contains(QLatin1Char('\\'))
        || requestedName == QStringLiteral(".")
        || requestedName == QStringLiteral("..")) {
        QMessageBox::warning(
            this, tr("文件名无效"),
            tr("请输入文件名，不要包含目录路径。"));
        return;
    }

    QString targetName;
    if (tab->type == DocumentTabType::OfficeDocument
        || tab->type == DocumentTabType::PluginDocument) {
        const QString suffix =
            QFileInfo(requestedName).suffix().toLower();
        targetName = requestedName;
        const bool supportedSuffix =
            suffix == QStringLiteral("docx")
            || suffix == QStringLiteral("xlsx")
            || suffix == QStringLiteral("csv")
            || DocumentTypes::isPluginFileType(suffix);
        if (!supportedSuffix) {
            targetName += QLatin1Char('.') + sourceInfo.suffix();
        }
    } else {
        targetName = DocumentTypes::normalizedFileName(
            requestedName, tab->type);
    }
    const QString oldPath = tab->filePath;
    const QString newPath =
        sourceInfo.dir().filePath(targetName);
    if (sourceInfo.absoluteFilePath()
        == QFileInfo(newPath).absoluteFilePath()) {
        return;
    }
    if (QFileInfo::exists(newPath)) {
        QMessageBox::warning(
            this, tr("无法重命名"),
            tr("同名文件已存在：\n%1")
                .arg(QDir::toNativeSeparators(newPath)));
        return;
    }
    QFile sourceFile(oldPath);
    if (!sourceFile.rename(newPath)) {
        QMessageBox::warning(
            this, tr("无法重命名"),
            tr("文件无法重命名：\n%1\n\n%2")
                .arg(
                    QDir::toNativeSeparators(oldPath),
                    sourceFile.errorString()));
        return;
    }

    updateDocumentPathsAfterRename(
        oldPath, newPath, false);
    if (m_secondaryTabIds.contains(tab->id)) {
        refreshSecondaryTabs(tab->id);
    }
    refreshNotebookTree();
    scheduleLinkRelations();
    showStatusMessage(
        tr("已重命名为 %1").arg(targetName), 3000);
}

void MarkdownEditorWindow::deleteDocumentFile(int index)
{
    if (index < 0 || index >= m_documentWorkspace->count()) {
        return;
    }
    activateDocumentTabForCommand(index);
    DocumentTab* tab = m_documentWorkspace->at(index);
    if (!tab || tab->filePath.isEmpty()
        || !QFileInfo::exists(tab->filePath)) {
        QMessageBox::warning(
            this, tr("无法删除文件"),
            tr("当前标签页没有可删除的磁盘文件。"));
        return;
    }

    const QString path = tab->filePath;
    const QString detail =
        tab->dirty
        ? tr("文件将从磁盘永久删除。\n"
             "未保存的内容会保留在一个解除路径的标签页中。\n\n%1")
              .arg(QDir::toNativeSeparators(path))
        : tr("文件将从磁盘永久删除，此操作无法撤销。\n\n%1")
              .arg(QDir::toNativeSeparators(path));
    const QMessageBox::StandardButton answer =
        QMessageBox::question(
            this, tr("删除文件"), detail,
            QMessageBox::Yes | QMessageBox::Cancel,
            QMessageBox::Cancel);
    if (answer != QMessageBox::Yes) {
        return;
    }
    QFile file(path);
    if (!file.remove()) {
        QMessageBox::warning(
            this, tr("无法删除文件"),
            tr("文件无法删除：\n%1\n\n%2")
                .arg(
                    QDir::toNativeSeparators(path),
                    file.errorString()));
        return;
    }

    detachDocumentsUnderPath(path, false);
    refreshNotebookTree();
    scheduleLinkRelations();
    showStatusMessage(
        tr("已删除文件 %1").arg(QFileInfo(path).fileName()),
        3500);
}

bool MarkdownEditorWindow::openMarkdownFile(const QString& filePath)
{
    if (filePath.isEmpty()) {
        return false;
    }

    const QString absolutePath =
        QFileInfo(filePath).canonicalFilePath().isEmpty()
            ? QFileInfo(filePath).absoluteFilePath()
            : QFileInfo(filePath).canonicalFilePath();
    if (!DocumentTypes::isSupportedExtension(absolutePath)) {
        showStatusMessage(
            tr("没有插件或内置查看器支持该文件类型：%1")
                .arg(QFileInfo(absolutePath).suffix()),
            4500);
        return false;
    }
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        if (!m_documentWorkspace->at(index)->filePath.isEmpty()
            && QFileInfo(m_documentWorkspace->at(index)->filePath)
                    .canonicalFilePath()
                == absolutePath) {
            m_documentTabsController->selectTab(index);
            return true;
        }
    }

    const DocumentTabType openedType =
        DocumentTypes::fromPath(absolutePath);
    if (openedType == DocumentTabType::OfficeDocument) {
        return openOfficeDocument(absolutePath) >= 0;
    }
    if (openedType == DocumentTabType::PluginDocument) {
        const QString suffix =
            QFileInfo(absolutePath).suffix().toLower();
        if (m_extensionRuntime) {
            for (const Nebula::Extensions::Extension& extension :
                 m_extensionRuntime->extensions()) {
                if (!extension.enabled) {
                    continue;
                }
                for (const Nebula::Extensions::ExtensionFileType& fileType :
                     extension.fileTypes) {
                    if (fileType.extension == suffix) {
                        return openPluginDocument(
                            extension.id, absolutePath) >= 0;
                    }
                }
            }
        }
        showStatusMessage(
            tr("没有插件处理 .%1 文件").arg(suffix), 4000);
        return false;
    }
    const bool binaryPreview =
        DocumentTypes::isReadOnlyFile(openedType);
    QFile file(filePath);
    const QIODevice::OpenMode openMode =
        binaryPreview
        ? QIODevice::ReadOnly
        : QIODevice::ReadOnly | QIODevice::Text;
    if (!file.open(openMode)) {
        QMessageBox::warning(
            this,
            tr("无法打开文件"),
            tr("文件无法读取：\n%1\n\n%2")
                .arg(
                    QFileInfo(filePath).absoluteFilePath(),
                    file.errorString()));
        return false;
    }

    if (binaryPreview) {
        file.close();
        addDocumentTab(
            QString(), absolutePath, QFileInfo(filePath).fileName(),
            true, openedType);
        showStatusMessage(
            openedType == DocumentTabType::Pdf
                ? tr("已在 WebEngine 中打开 PDF：%1")
                      .arg(QFileInfo(filePath).fileName())
                : (openedType == DocumentTabType::Video
                   ? tr("已打开视频：%1")
                         .arg(QFileInfo(filePath).fileName())
                   : tr("已打开图片：%1")
                         .arg(QFileInfo(filePath).fileName())),
            3000);
        return true;
    }

    QTextStream stream(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    stream.setCodec("UTF-8");
#else
    stream.setEncoding(QStringConverter::Utf8);
#endif
    const QString content = stream.readAll();
    if (content.size() > DocumentLimits::ChunkedLoadCharacters) {
        const QString title = QFileInfo(filePath).fileName();
        const int index = addDocumentTab(
            content.left(DocumentLimits::InitialLoadChunkCharacters),
            absolutePath,
            title,
            true,
            openedType,
            QString(),
            true);
        DocumentTab* tab = m_documentWorkspace->at(index);
        const quint64 loadSerial = m_documentWorkspace->beginLargeLoad(
            index,
            content,
            DocumentLimits::InitialLoadChunkCharacters);
        if (openedType == DocumentTabType::Markdown
            && m_previewCoordinator->backend()
                == MarkdownRenderer::Backend::WebEngine) {
            m_previewCoordinator->startFastPreviewFromSource(
                Nebula::RelationshipGraph::WikiLink::
                    renderAsMarkdownLinks(content),
                content.size()
                    <= DocumentLimits::AutomaticPreviewCharacters,
                renderOptions());
        }
        showLoadingDocumentPreviewHint(
            tab->loadOffset * 100 / qMax(1, content.size()));
        showStatusMessage(
            tr("正在加载 %1：%2%")
                .arg(title)
                .arg(tab->loadOffset * 100 / qMax(1, content.size())),
            0);
        QTimer::singleShot(0, this, [this, loadSerial] {
            continueLargeDocumentLoad(loadSerial);
        });
        return true;
    }

    addDocumentTab(
        content, absolutePath, QFileInfo(filePath).fileName(),
        true, openedType);
    showStatusMessage(
        tr("已打开 %1").arg(QFileInfo(filePath).fileName()), 3000);
    return true;
}

void MarkdownEditorWindow::continueLargeDocumentLoad(quint64 loadSerial)
{
    DocumentTab* tab =
        m_documentWorkspace->findByLoadSerial(loadSerial);
    const int tabIndex = m_documentWorkspace->indexOf(tab);
    if (!tab || !tab->loading) {
        return;
    }

    QElapsedTimer frameBudget;
    frameBudget.start();
    m_switchingDocument = true;
    while (tab->loadOffset < tab->loadContent.size()
           && frameBudget.elapsed()
               < DocumentLimits::LoadFrameBudgetMs) {
        const int end = qMin(
            tab->loadContent.size(),
            tab->loadOffset + DocumentLimits::LoadChunkCharacters);
        QTextCursor cursor(tab->document);
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(
            tab->loadContent.mid(
                tab->loadOffset, end - tab->loadOffset));
        tab->loadOffset = end;
    }
    m_switchingDocument = false;

    const int percentage =
        tab->loadOffset * 100 / qMax(1, tab->loadContent.size());
    if (tabIndex == m_documentWorkspace->currentIndex()) {
        updateDocumentStatus();
        showLoadingDocumentPreviewHint(percentage);
        showStatusMessage(
            tr("正在加载 %1：%2%")
                .arg(tab->title)
                .arg(percentage),
            0);
    }

    if (tab->loadOffset < tab->loadContent.size()) {
        QTimer::singleShot(0, this, [this, loadSerial] {
            continueLargeDocumentLoad(loadSerial);
        });
        return;
    }

    m_documentWorkspace->finishLargeLoad(tabIndex);
    m_documentTabsController->updateTab(tabIndex);

    if (tabIndex == m_documentWorkspace->currentIndex()) {
        m_documentWorkspace->setCurrentSavedContent(QString());
        m_documentWorkspace->setCurrentDirty(false);
        m_editor->setReadOnly(false);
        updateDocumentStatus();
        m_outlineNeedsRefresh = true;
        m_previewStale = true;
        if (isPreviewVisible()) {
            if (tab->type == DocumentTabType::Markdown
                && m_previewCoordinator->backend()
                    == MarkdownRenderer::Backend::WebEngine
                && m_previewCoordinator->fastRenderedCount() > 0) {
                m_previewStale = false;
                if (m_outlineDock && m_outlineDock->isVisible()) {
                    m_outlineTimer->start(600);
                }
            } else if (tab->document->characterCount()
                       > DocumentLimits::AutomaticPreviewCharacters) {
                showLargeDocumentPreviewHint();
            } else {
                renderPreview();
            }
        }
        showStatusMessage(
            tr("已打开 %1").arg(tab->title), 3000);
    }
}

void MarkdownEditorWindow::openPreviewLink(const QUrl& url)
{
    QString wikiTarget;
    QString wikiFragment;
    if (Nebula::RelationshipGraph::WikiLink::decodeUrl(
            url, &wikiTarget, &wikiFragment)) {
        openWikiLink(wikiTarget, wikiFragment);
        return;
    }
    const QString scheme = url.scheme().toLower();
    if (scheme == QStringLiteral("http")
        || scheme == QStringLiteral("https")) {
        QDesktopServices::openUrl(url);
    } else if (scheme.isEmpty()
               && url.toString().startsWith(QLatin1Char('#'))
               && isPreviewVisible()) {
        m_previewCoordinator->openInternalAnchor(url.fragment());
    } else {
        openDocumentLink(url.toString(QUrl::FullyEncoded));
    }
}

void MarkdownEditorWindow::openDocumentLink(
    const QString& target)
{
    const QUrl targetUrl(target.trimmed());
    const QString scheme = targetUrl.scheme().toLower();
    if (targetUrl.isValid()
        && (scheme == QStringLiteral("http")
            || scheme == QStringLiteral("https")
            || scheme == QStringLiteral("mailto"))) {
        if (!QDesktopServices::openUrl(targetUrl)) {
            showStatusMessage(
                tr("无法打开链接：%1").arg(target), 3000);
        }
        return;
    }
    QString fragment;
    const QString path =
        Nebula::RelationshipGraph::MarkdownLink::resolveLocalPath(
            m_documentWorkspace->currentFilePath(),
            target, &fragment);
    if (path.isEmpty()) {
        if (target.trimmed().startsWith(QLatin1Char('#'))) {
            revealWikiLinkHeading(QUrl(target).fragment());
        } else {
            showStatusMessage(
                tr("单链目标不存在：%1").arg(target), 3000);
        }
        return;
    }
    if (!openMarkdownFile(path)) {
        showStatusMessage(
            tr("无法打开单链文档：%1").arg(path), 3000);
        return;
    }
    if (!fragment.trimmed().isEmpty()) {
        QTimer::singleShot(0, this, [this, fragment] {
            revealWikiLinkHeading(fragment);
        });
    }
}

void MarkdownEditorWindow::openWikiLink(
    const QString& target,
    const QString& fragment)
{
    const QString sourcePath =
        m_documentWorkspace->currentFilePath();
    QString path =
        Nebula::RelationshipGraph::WikiLink::resolve(
            sourcePath, target, notebookRootPaths());
    if (path.isEmpty()) {
        const QString cleanTarget =
            target.section(QLatin1Char('#'), 0, 0).trimmed();
        const auto choice = QMessageBox::question(
            this,
            tr("双链目标不存在"),
            tr("知识库中找不到“%1”。\n\n要新建这篇笔记吗？")
                .arg(cleanTarget),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::Yes);
        if (choice != QMessageBox::Yes) {
            return;
        }

        const QFileInfo targetInfo(cleanTarget);
        if (cleanTarget.isEmpty() || targetInfo.isAbsolute()) {
            showStatusMessage(
                tr("无法创建双链目标：%1").arg(cleanTarget), 3000);
            return;
        }

        QString root = notebookRootForPath(sourcePath);
        if (root.isEmpty()) {
            root = notebookRootPaths().value(0);
        }
        if (root.isEmpty()) {
            showStatusMessage(
                tr("请先添加知识库，再创建双链笔记。"), 3000);
            return;
        }

        const QString relativeTarget =
            QDir::fromNativeSeparators(cleanTarget);
        const QString sourceDirectory =
            sourcePath.isEmpty()
                ? root : QFileInfo(sourcePath).absolutePath();
        const QString baseDirectory =
            relativeTarget.contains(QLatin1Char('/'))
                ? root : sourceDirectory;
        QString newPath = QDir::cleanPath(
            QDir(baseDirectory).filePath(relativeTarget));
        const QString cleanRoot = QDir::cleanPath(root);
        if (QFileInfo(newPath).suffix().isEmpty()) {
            newPath += QStringLiteral(".md");
        }
#ifdef Q_OS_WIN
        constexpr Qt::CaseSensitivity pathSensitivity =
            Qt::CaseInsensitive;
#else
        constexpr Qt::CaseSensitivity pathSensitivity =
            Qt::CaseSensitive;
#endif
        if (newPath != cleanRoot
            && !newPath.startsWith(
                cleanRoot + QLatin1Char('/'),
                pathSensitivity)) {
            showStatusMessage(
                tr("双链目标超出了知识库目录范围。"), 3000);
            return;
        }
        if (!QDir().mkpath(QFileInfo(newPath).absolutePath())) {
            showStatusMessage(
                tr("无法创建双链目标目录。"), 3000);
            return;
        }

        QSaveFile file(newPath);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            showStatusMessage(
                tr("无法创建双链目标：%1").arg(file.errorString()),
                3000);
            return;
        }
        const QString title = QFileInfo(newPath).completeBaseName();
        file.write(tr("# %1\n\n").arg(title).toUtf8());
        if (!file.commit()) {
            showStatusMessage(
                tr("无法保存双链目标：%1").arg(file.errorString()),
                3000);
            return;
        }
        path = newPath;
        refreshNotebookTree();
    }

    if (!openMarkdownFile(path)) {
        showStatusMessage(
            tr("无法打开双链笔记：%1").arg(path), 3000);
        return;
    }
    if (!fragment.trimmed().isEmpty()) {
        QTimer::singleShot(0, this, [this, fragment] {
            revealWikiLinkHeading(fragment);
        });
    }
}

void MarkdownEditorWindow::revealWikiLinkHeading(
    const QString& fragment)
{
    updateHeadingOutline();
    const QString wanted = fragment.trimmed();
    auto normalized = [](QString value) {
        value = value.trimmed().toLower();
        value.remove(
            QRegularExpression(QStringLiteral(
                "[\\s\\-_`*#]+")));
        return value;
    };
    const QString wantedKey = normalized(wanted);
    const MarkdownOutline::Entry* match = nullptr;
    for (const MarkdownOutline::Entry& entry : m_outlineEntries) {
        if (entry.text.trimmed().compare(
                wanted, Qt::CaseInsensitive) == 0) {
            match = &entry;
            break;
        }
        if (!wantedKey.isEmpty()
            && normalized(entry.text) == wantedKey) {
            match = &entry;
            break;
        }
    }
    if (!match) {
        showStatusMessage(
            tr("未找到双链标题：%1").arg(fragment), 2500);
        return;
    }

    const QTextBlock block =
        m_editor->document()->findBlockByNumber(match->line);
    if (block.isValid()) {
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::StartOfBlock);
        m_editor->setTextCursor(cursor);
        m_editor->centerCursor();
    }
    jumpPreviewToHeading(match->index, match->text);
}

QString MarkdownEditorWindow::notebookRootForPath(
    const QString& path) const
{
    if (path.isEmpty()) {
        return QString();
    }
    const QString canonical =
        QFileInfo(path).canonicalFilePath().isEmpty()
            ? QDir::cleanPath(QFileInfo(path).absoluteFilePath())
            : QDir::cleanPath(QFileInfo(path).canonicalFilePath());
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity pathSensitivity =
        Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity pathSensitivity =
        Qt::CaseSensitive;
#endif
    for (const NotebookInfo& notebook :
         m_notebookRepository.notebooks()) {
        const QString root = QDir::cleanPath(notebook.rootPath);
        if (canonical.compare(root, pathSensitivity) == 0
            || canonical.startsWith(
                root + QLatin1Char('/'),
                pathSensitivity)) {
            return notebook.rootPath;
        }
    }
    return QString();
}

void MarkdownEditorWindow::copyPreviewText(const QString& text)
{
    QApplication::clipboard()->setText(text);
}

void MarkdownEditorWindow::togglePreviewTask(int taskIndex)
{
    toggleTaskAtIndex(taskIndex);
}
