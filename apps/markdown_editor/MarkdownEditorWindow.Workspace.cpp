#include "MarkdownEditorWindow.h"

#include "MarkdownTextEdit.h"
#include "app/AppLanguage.h"
#include "app/StartupTrace.h"
#include "ai/AiExtensionsPage.h"
#include "ai/AiTranscriptBuilder.h"
#include "ai/ConversationController.h"
#include "ai/ConversationPanel.h"
#include "ai/DocumentSkillPanel.h"
#include "ai/McpToolBridge.h"
#include "ai/SharedAiConfig.h"
#include "document/DocumentDropTarget.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentTypes.h"
#include "extensions/WebExtensionPage.h"
#include "graph/RelationshipGraphPageController.h"
#include "notebooks/NotebookPanel.h"
#include "novel/NovelWorkbenchPanel.h"
#include "preview/PreviewCoordinator.h"

#include <nebula/markdown/MarkdownRuntime.h>
#include <nebula/extensions/ExtensionRuntime.h>
#include <nebula/mcp/McpRuntime.h>
#include <nebula/skills/SkillRuntime.h>
#include <nebula/settings/widget/SettingsDialog.h>

#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QGridLayout>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryFile>
#include <QTextCursor>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>

void MarkdownEditorWindow::startBackgroundInitialization()
{
    initializeDeferredServices();
}

void MarkdownEditorWindow::finishStartupPresentation()
{
    m_startupPresentationComplete = true;
    if (m_startupWebEngineUpgradePending) {
        m_startupWebEngineUpgradePending = false;
        QTimer::singleShot(0, this, [this] {
            if (m_previewCoordinator->backend()
                    == MarkdownRenderer::Backend::WebEngine
                && isPreviewVisible()) {
                renderPreview();
            }
        });
    }
    QTimer::singleShot(0, this, [this] {
        startBackgroundInitialization();
    });
}

void MarkdownEditorWindow::initializeDeferredServices()
{
    if (m_deferredServicesInitialized) {
        return;
    }
    m_deferredServicesInitialized = true;
    StartupTrace::mark(QStringLiteral("deferred.begin"));
    if (m_skillRuntime) {
        m_skillRuntime->refresh();
    }
    StartupTrace::mark(QStringLiteral("deferred.skills"));
    if (m_mcpRuntime) {
        m_mcpRuntime->load();
    }
    StartupTrace::mark(QStringLiteral("deferred.mcp"));
    loadAiConversations();
    StartupTrace::mark(QStringLiteral("deferred.conversations"));
    loadNotebooks();
    StartupTrace::mark(QStringLiteral("deferred.notebooks"));
    if (m_novelWorkbenchPanel && !m_novelProject.isValid()) {
        QSettings settings(
            QStringLiteral("Nebula"),
            QStringLiteral("Nebula Markdown Editor"));
        const QString lastProject =
            settings.value(
                QStringLiteral("novel/lastProjectPath"))
                .toString();
        if (!lastProject.isEmpty()
            && QFileInfo::exists(
                QDir(lastProject).filePath(
                    QStringLiteral(".nebula/novel.json")))) {
            m_novelWorkbenchPanel->openProject(lastProject);
        }
    }
    if (m_aiExtensionsPage && m_aiExtensionsPage->isVisible()) {
        refreshAiExtensions();
        StartupTrace::mark(QStringLiteral("deferred.ai_extensions"));
    }
    StartupTrace::mark(QStringLiteral("deferred.end"));
}

void MarkdownEditorWindow::loadAiConversations()
{
    QString error;
    if (!m_conversationController->load(&error)) {
        statusBar()->showMessage(
            tr("AI 会话加载失败：%1").arg(error), 5000);
    }
}

void MarkdownEditorWindow::saveAiConversations()
{
    QString error;
    if (!m_conversationController->save(&error)) {
        statusBar()->showMessage(
            tr("AI 会话保存失败：%1").arg(error), 5000);
    }
}

void MarkdownEditorWindow::deleteAiConversation(int index)
{
    const QVector<Conversation>& conversations =
        m_conversationController->conversations();
    if (m_conversationController->isBusy()
        || index < 0 || index >= conversations.size()) {
        return;
    }
    const Conversation conversation = conversations.at(index);
    const QString title = conversation.title.trimmed().isEmpty()
        ? tr("新对话") : conversation.title;
    if (QMessageBox::question(
            this,
            tr("删除对话"),
            tr("确定删除“%1”吗？此操作无法撤销。").arg(title),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    for (int documentIndex = m_documentWorkspace->count() - 1;
         documentIndex >= 0; --documentIndex) {
        const DocumentTab* tab = m_documentWorkspace->at(documentIndex);
        if (tab->type == DocumentTabType::AiConversation
            && tab->conversationId == conversation.id) {
            closeDocumentTab(documentIndex);
        }
    }

    m_conversationController->removeConversation(index);
    statusBar()->showMessage(tr("已删除对话：%1").arg(title), 2500);
}

int MarkdownEditorWindow::ensureAiConversationTab(
    bool activate, const QString& conversationId)
{
    if (m_conversationController->conversations().isEmpty()) {
        loadAiConversations();
    }
    if (m_conversationController->currentIndex() < 0
        && !m_conversationController->conversations().isEmpty()) {
        m_conversationController->selectConversation(0);
    }
    int aiTabIndex = m_documentWorkspace->indexOfType(
        DocumentTabType::AiConversation);
    QString targetId = conversationId;
    if (targetId.isEmpty() && aiTabIndex >= 0) {
        targetId = m_documentWorkspace->at(aiTabIndex)->conversationId;
    }
    if (targetId.isEmpty()) {
        if (const Conversation* current =
                m_conversationController->current()) {
            targetId = current->id;
        }
    }
    if (!targetId.isEmpty()) {
        m_conversationController->selectConversation(targetId);
    }
    if (aiTabIndex < 0) {
        const Conversation* conversation =
            m_conversationController->current();
        const QString transcript = conversation
            ? buildAiTranscript(*conversation)
            : QStringLiteral("# NEBULA\n\n");
        aiTabIndex = addDocumentTab(
            transcript, QString(), tr("NEBULA"), false,
            DocumentTabType::AiConversation, targetId);
    } else if (!targetId.isEmpty()) {
        m_documentWorkspace->at(aiTabIndex)->conversationId = targetId;
    }

    if (activate) {
        m_documentTabsController->selectTab(aiTabIndex);
        refreshAiTranscript(true);
    }
    return aiTabIndex;
}

int MarkdownEditorWindow::ensureSettingsTab(bool activate)
{
    int settingsIndex = m_documentWorkspace->indexOfType(
        DocumentTabType::Settings);

    if (!m_settingsPage && m_workspaceLayout) {
        m_aiConfig = SharedAiConfig::load();
        m_settingsPage = new SettingsDialog(
            m_aiConfig, m_workspaceLayout->parentWidget());
        m_settingsPage->setObjectName(QStringLiteral("InlineSettingsPage"));
        m_settingsPage->setEmbeddedMode(true);
        m_settingsPage->hide();
        m_workspaceLayout->addWidget(m_settingsPage, 0, 0, 2, 1);

        auto closeSettingsTab = [this] {
            const int index = m_documentWorkspace->indexOfType(
                DocumentTabType::Settings);
            if (index < 0) {
                return;
            }
            if (index != m_documentWorkspace->currentIndex()) {
                m_documentTabsController->selectTab(index);
            }
            closeDocumentTab(index);
        };
        connect(m_settingsPage, &SettingsDialog::embeddedCanceled,
                this, [closeSettingsTab] {
                    closeSettingsTab();
                });
        connect(m_settingsPage, &SettingsDialog::embeddedAccepted,
                this, [this, closeSettingsTab] {
                    const AppConfig config = m_settingsPage->config();
                    const bool languageChanged =
                        AppLanguage::normalizePreference(
                            config.interfaceLanguage)
                        != AppLanguage::normalizePreference(
                            m_aiConfig.interfaceLanguage);
                    SharedAiConfig::save(config);
                    m_aiConfig = SharedAiConfig::load();
                    m_conversationController->setConfig(m_aiConfig);
                    closeSettingsTab();
                    applyTheme();
                    refreshThemeChoices();
                    applyRenderBackend(
                        MarkdownRenderer::backendFromId(
                            m_aiConfig.markdownRenderer));
                    statusBar()->showMessage(
                        languageChanged
                            ? tr("语言已保存，重新启动程序后生效。")
                            : tr("设置已保存"),
                        languageChanged ? 5000 : 2500);
                });
    }

    if (settingsIndex < 0) {
        settingsIndex = addDocumentTab(
            QString(), QString(), tr("设置"), false,
            DocumentTabType::Settings);
    }
    if (activate) {
        m_documentTabsController->selectTab(settingsIndex);
    }
    return settingsIndex;
}

int MarkdownEditorWindow::ensureRelationshipGraphTab(bool activate)
{
    if (!m_deferredServicesInitialized) {
        initializeDeferredServices();
    }
    int graphIndex = m_documentWorkspace->indexOfType(
        DocumentTabType::RelationshipGraph);

    const DocumentTab* activeTab =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (activeTab
        && activeTab->type != DocumentTabType::RelationshipGraph
        && !activeTab->filePath.isEmpty()) {
        m_relationshipGraphSourcePath = activeTab->filePath;
    }

    if (graphIndex < 0) {
        graphIndex = addDocumentTab(
            QString(), QString(), tr("关系图谱"), false,
            DocumentTabType::RelationshipGraph);
    }
    if (activate) {
        m_documentTabsController->selectTab(graphIndex);
    }
    return graphIndex;
}

int MarkdownEditorWindow::ensureAiExtensionsTab(bool activate)
{
    if (!m_deferredServicesInitialized) {
        initializeDeferredServices();
    }
    int extensionsIndex = m_documentWorkspace->indexOfType(
        DocumentTabType::AiExtensions);
    if (extensionsIndex < 0) {
        extensionsIndex = addDocumentTab(
            QString(), QString(), tr("扩展中心"), false,
            DocumentTabType::AiExtensions);
    }
    if (activate) {
        m_documentTabsController->selectTab(extensionsIndex);
    }
    return extensionsIndex;
}

int MarkdownEditorWindow::openWebExtension(
    const QString& id,
    const QString& commandId)
{
    if (!m_extensionRuntime || !m_workspaceLayout) {
        return -1;
    }
    QString error;
    m_extensionRuntime->refresh(&error);
    const Nebula::Extensions::Extension* extension =
        m_extensionRuntime->find(id);
    if (!extension || !extension->enabled) {
        statusBar()->showMessage(
            error.isEmpty()
                ? tr("插件不存在或已停用：%1").arg(id)
                : error,
            4000);
        return -1;
    }
    for (int index = 0;
         index < m_documentWorkspace->count(); ++index) {
        const DocumentTab* tab =
            m_documentWorkspace->at(index);
        if (tab
            && tab->type == DocumentTabType::WebExtension
            && tab->extensionId == id) {
            closeDocumentTab(index);
            break;
        }
    }

    quint64 anchorTabId = 0;
    DocumentTab* anchorTab = nullptr;
    const DocumentTab* current =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (current
        && current->type == DocumentTabType::Markdown) {
        anchorTabId = current->id;
            anchorTab =
                m_documentWorkspace->at(
                    m_documentWorkspace->currentIndex());
    } else {
        for (int index = m_documentWorkspace->count() - 1;
             index >= 0; --index) {
            const DocumentTab* tab =
                m_documentWorkspace->at(index);
            if (tab
                && tab->type == DocumentTabType::Markdown) {
                anchorTabId = tab->id;
                anchorTab =
                    m_documentWorkspace->at(index);
                break;
            }
        }
    }

    QUrl sourceUrl;
    QString sourceName;
    DocumentTab* sourceTab = nullptr;
    if (current
        && current->type != DocumentTabType::WebExtension
        && current->type != DocumentTabType::AiExtensions
        && current->type != DocumentTabType::Settings
        && current->type != DocumentTabType::RelationshipGraph
        && current->type != DocumentTabType::AiConversation
        && (!current->filePath.isEmpty()
            || current->type == DocumentTabType::Markdown)) {
        sourceTab = m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    }
    if (!sourceTab) {
        sourceTab = anchorTab;
    }
    int anchorPosition = -1;
    int selectionStart = -1;
    int selectionEnd = -1;
    if (anchorTab) {
        QTextCursor cursor(anchorTab->document);
        if (anchorTab == current) {
            cursor = m_editor->textCursor();
        } else {
            cursor.setPosition(qBound(
                0,
                anchorTab->cursorPosition,
                qMax(0, anchorTab->document->characterCount() - 1)));
        }
        anchorPosition = cursor.position();
        if (cursor.hasSelection()) {
            selectionStart =
                qMin(cursor.anchor(), cursor.position());
            selectionEnd =
                qMax(cursor.anchor(), cursor.position());
        }
    }
    if (sourceTab) {
        if (!sourceTab->filePath.isEmpty()
            && QFileInfo::exists(sourceTab->filePath)) {
            sourceUrl =
                QUrl::fromLocalFile(sourceTab->filePath);
            sourceName =
                QFileInfo(sourceTab->filePath).fileName();
        } else if (sourceTab == anchorTab) {
            const QString inboxDirectory =
                QDir(
                    m_extensionRuntime->dataDirectoryFor(id))
                    .filePath(QStringLiteral("inbox"));
            QDir().mkpath(inboxDirectory);
            auto* snapshot = new QTemporaryFile(
                QDir(inboxDirectory).filePath(
                    QStringLiteral("document-XXXXXX.md")),
                this);
            snapshot->setAutoRemove(true);
            if (snapshot->open()) {
                snapshot->write(
                    sourceTab->document->toPlainText().toUtf8());
                snapshot->flush();
                snapshot->close();
                sourceUrl =
                    QUrl::fromLocalFile(snapshot->fileName());
                sourceName = sourceTab->title.isEmpty()
                    ? QStringLiteral("untitled.md")
                    : sourceTab->title;
            } else {
                snapshot->deleteLater();
            }
        }
    }

    const int index = addDocumentTab(
        QString(), QString(), extension->name, false,
        DocumentTabType::WebExtension, QString(), false, id);
    DocumentTab* tab = m_documentWorkspace->at(index);
    if (!tab) {
        return -1;
    }
    auto* page = new WebExtensionPage(
        extension->id,
        extension->name,
        m_extensionRuntime->entryUrl(extension->id),
        extension->directory,
        m_extensionRuntime->dataDirectoryFor(extension->id),
        extension->permissions,
        m_workspaceLayout->parentWidget(),
        sourceUrl,
        sourceName,
        commandId,
        anchorPosition,
        selectionStart,
        selectionEnd);
    page->hide();
    m_workspaceLayout->addWidget(page, 0, 0);
    m_extensionPages.insert(tab->id, page);
    connect(
        page, &WebExtensionPage::titleChanged,
        this, [this, tabId = tab->id](const QString& title) {
            const int index =
                m_documentWorkspace->indexOfId(tabId);
            if (index < 0) {
                return;
            }
            m_documentWorkspace->at(index)->title = title;
            m_documentTabsController->updateTab(index);
            updateToolbarDocumentName();
            updateWindowTitle();
        });
    connect(
        page, &WebExtensionPage::markdownInsertionRequested,
        this, [this, anchorTabId](const QString& markdown) {
            insertExtensionMarkdown(anchorTabId, markdown);
        });
    connect(
        page, &WebExtensionPage::documentReplacementRequested,
        this,
        [this, anchorTabId](
            int start,
            int end,
            const QString& hash,
            const QString& replacement) {
            replaceExtensionDocumentRange(
                anchorTabId, start, end, hash, replacement);
        });
    connect(
        page, &WebExtensionPage::statusMessage,
        this, [this](const QString& message) {
            statusBar()->showMessage(message, 4000);
        });
    m_documentTabsController->selectTab(index);
    return index;
}

int MarkdownEditorWindow::openOfficeDocument(
    const QString& filePath)
{
    if (!m_extensionRuntime || !m_workspaceLayout
        || filePath.isEmpty()) {
        return -1;
    }
    const QFileInfo fileInfo(filePath);
    const QString absolutePath =
        fileInfo.canonicalFilePath().isEmpty()
        ? fileInfo.absoluteFilePath()
        : fileInfo.canonicalFilePath();
    for (int index = 0;
         index < m_documentWorkspace->count(); ++index) {
        const DocumentTab* tab =
            m_documentWorkspace->at(index);
        if (tab
            && tab->type == DocumentTabType::OfficeDocument
            && QFileInfo(tab->filePath).absoluteFilePath()
                == absolutePath) {
            m_documentTabsController->selectTab(index);
            return index;
        }
    }

    QString error;
    m_extensionRuntime->refresh(&error);
    const Nebula::Extensions::Extension* extension =
        m_extensionRuntime->find(QStringLiteral("nebula-office"));
    if (!extension || !extension->enabled) {
        statusBar()->showMessage(
            error.isEmpty()
                ? tr("Office Preview 插件不可用。")
                : error,
            4500);
        return -1;
    }

    quint64 anchorTabId = 0;
    const DocumentTab* current =
        m_documentWorkspace->at(
            m_documentWorkspace->currentIndex());
    if (current
        && current->type == DocumentTabType::Markdown) {
        anchorTabId = current->id;
    } else {
        for (int index = m_documentWorkspace->count() - 1;
             index >= 0; --index) {
            const DocumentTab* tab =
                m_documentWorkspace->at(index);
            if (tab
                && tab->type == DocumentTabType::Markdown) {
                anchorTabId = tab->id;
                break;
            }
        }
    }

    const int index = addDocumentTab(
        QString(), absolutePath, fileInfo.fileName(), false,
        DocumentTabType::OfficeDocument, QString(), false,
        extension->id);
    DocumentTab* tab = m_documentWorkspace->at(index);
    if (!tab) {
        return -1;
    }
    auto* page = new WebExtensionPage(
        extension->id,
        extension->name,
        m_extensionRuntime->entryUrl(extension->id),
        extension->directory,
        m_extensionRuntime->dataDirectoryFor(extension->id),
        extension->permissions,
        m_workspaceLayout->parentWidget(),
        QUrl::fromLocalFile(absolutePath),
        fileInfo.fileName());
    page->hide();
    m_workspaceLayout->addWidget(page, 0, 0);
    m_extensionPages.insert(tab->id, page);
    connect(
        page, &WebExtensionPage::markdownInsertionRequested,
        this, [this, anchorTabId](const QString& markdown) {
            insertExtensionMarkdown(anchorTabId, markdown);
        });
    connect(
        page, &WebExtensionPage::statusMessage,
        this, [this](const QString& message) {
            statusBar()->showMessage(message, 4000);
        });
    m_documentTabsController->selectTab(index);
    statusBar()->showMessage(
        tr("正在使用 Office Preview 打开 %1")
            .arg(fileInfo.fileName()),
        3000);
    return index;
}

int MarkdownEditorWindow::openPluginDocument(
    const QString& extensionId,
    const QString& filePath)
{
    if (!m_extensionRuntime || !m_workspaceLayout
        || extensionId.isEmpty() || filePath.isEmpty()) {
        return -1;
    }
    const QFileInfo fileInfo(filePath);
    const QString absolutePath =
        fileInfo.canonicalFilePath().isEmpty()
        ? fileInfo.absoluteFilePath()
        : fileInfo.canonicalFilePath();
    for (int index = 0;
         index < m_documentWorkspace->count(); ++index) {
        const DocumentTab* tab =
            m_documentWorkspace->at(index);
        if (tab
            && tab->type == DocumentTabType::PluginDocument
            && tab->extensionId == extensionId
            && QFileInfo(tab->filePath).absoluteFilePath()
                == absolutePath) {
            m_documentTabsController->selectTab(index);
            return index;
        }
    }

    QString error;
    m_extensionRuntime->refresh(&error);
    const Nebula::Extensions::Extension* extension =
        m_extensionRuntime->find(extensionId);
    if (!extension || !extension->enabled) {
        statusBar()->showMessage(
            error.isEmpty()
                ? tr("插件不可用：%1").arg(extensionId)
                : error,
            4500);
        return -1;
    }

    quint64 anchorTabId = 0;
    for (int index = m_documentWorkspace->count() - 1;
         index >= 0; --index) {
        const DocumentTab* tab =
            m_documentWorkspace->at(index);
        if (tab
            && tab->type == DocumentTabType::Markdown) {
            anchorTabId = tab->id;
            break;
        }
    }

    const int index = addDocumentTab(
        QString(), absolutePath, fileInfo.fileName(), false,
        DocumentTabType::PluginDocument, QString(), false,
        extension->id);
    DocumentTab* tab = m_documentWorkspace->at(index);
    if (!tab) {
        return -1;
    }
    auto* page = new WebExtensionPage(
        extension->id,
        extension->name,
        m_extensionRuntime->entryUrl(extension->id),
        extension->directory,
        m_extensionRuntime->dataDirectoryFor(extension->id),
        extension->permissions,
        m_workspaceLayout->parentWidget(),
        QUrl::fromLocalFile(absolutePath),
        fileInfo.fileName());
    page->hide();
    m_workspaceLayout->addWidget(page, 0, 0);
    m_extensionPages.insert(tab->id, page);
    connect(
        page, &WebExtensionPage::markdownInsertionRequested,
        this, [this, anchorTabId](const QString& markdown) {
            insertExtensionMarkdown(anchorTabId, markdown);
        });
    connect(
        page, &WebExtensionPage::documentReplacementRequested,
        this,
        [this, anchorTabId](
            int start,
            int end,
            const QString& hash,
            const QString& replacement) {
            replaceExtensionDocumentRange(
                anchorTabId, start, end, hash, replacement);
        });
    connect(
        page, &WebExtensionPage::statusMessage,
        this, [this](const QString& message) {
            statusBar()->showMessage(message, 4000);
        });
    m_documentTabsController->selectTab(index);
    return index;
}

void MarkdownEditorWindow::insertExtensionMarkdown(
    quint64 anchorTabId,
    const QString& markdown)
{
    int target = m_documentWorkspace->indexOfId(anchorTabId);
    if (target < 0
        || !m_documentWorkspace->at(target)
        || m_documentWorkspace->at(target)->type
            != DocumentTabType::Markdown) {
        target = -1;
        for (int index = 0;
             index < m_documentWorkspace->count(); ++index) {
            if (m_documentWorkspace->at(index)->type
                == DocumentTabType::Markdown) {
                target = index;
                break;
            }
        }
    }
    if (target < 0) {
        QApplication::clipboard()->setText(markdown);
        statusBar()->showMessage(
            tr("没有可插入的 Markdown 文档，内容已复制到剪贴板。"),
            4000);
        return;
    }
    m_documentTabsController->selectTab(target);
    QTextCursor cursor = m_editor->textCursor();
    cursor.insertText(markdown);
    m_editor->setTextCursor(cursor);
    m_editor->setFocus();
    statusBar()->showMessage(
        tr("插件内容已插入 Markdown 文档。"), 2500);
}

void MarkdownEditorWindow::replaceExtensionDocumentRange(
    quint64 anchorTabId,
    int start,
    int end,
    const QString& expectedSha256,
    const QString& replacement)
{
    const int target = m_documentWorkspace->indexOfId(anchorTabId);
    DocumentTab* tab = m_documentWorkspace->at(target);
    if (!tab || tab->type != DocumentTabType::Markdown) {
        statusBar()->showMessage(
            tr("插件关联的 Markdown 文档已经关闭，无法替换。"),
            4000);
        return;
    }
    const int maximum = qMax(
        0, tab->document->characterCount() - 1);
    if (start < 0 || end < start || end > maximum) {
        statusBar()->showMessage(
            tr("插件提交的替换范围无效。"), 4000);
        return;
    }
    QTextCursor range(tab->document);
    range.setPosition(start);
    range.setPosition(end, QTextCursor::KeepAnchor);
    QString current = range.selectedText();
    current.replace(
        QChar::ParagraphSeparator, QLatin1Char('\n'));
    current.replace(
        QChar::LineSeparator, QLatin1Char('\n'));
    const QString actualHash = QString::fromLatin1(
        QCryptographicHash::hash(
            current.toUtf8(), QCryptographicHash::Sha256)
            .toHex());
    if (actualHash != expectedSha256.toLower()) {
        statusBar()->showMessage(
            tr("Markdown 原文已经变化，已拒绝插件的过期替换。"),
            4500);
        return;
    }
    range.insertText(replacement);
    tab->dirty = true;
    if (target == m_documentWorkspace->currentIndex()) {
        m_editor->setTextCursor(range);
    }
    m_documentTabsController->updateTab(target);
    updateWindowTitle();
    updateDocumentStatus();
    statusBar()->showMessage(
        tr("插件已替换 Markdown 原选区。"), 3000);
}

QStringList MarkdownEditorWindow::notebookRootPaths() const
{
    QStringList roots;
    for (const NotebookInfo& notebook :
         m_notebookRepository.notebooks()) {
        if (!notebook.rootPath.isEmpty()
            && !roots.contains(notebook.rootPath)) {
            roots.append(notebook.rootPath);
        }
    }
    return roots;
}

QStringList MarkdownEditorWindow::workspaceSkillDirectories() const
{
    QStringList directories;
    for (const QString& root : notebookRootPaths()) {
        const QString directory =
            QDir(root).filePath(QStringLiteral(".nebula/skills"));
        if (!directories.contains(directory)) {
            directories.append(directory);
        }
    }
    return directories;
}

void MarkdownEditorWindow::refreshRelationshipGraph()
{
    if (!m_relationshipGraphPage) {
        return;
    }
    m_relationshipGraphPage->refresh(
        notebookRootPaths(),
        m_relationshipGraphSourcePath,
        m_darkTheme);
    updateDocumentStatus();
}

void MarkdownEditorWindow::setRelationshipGraphViewMode(int mode)
{
    if (m_relationshipGraphPage) {
        m_relationshipGraphPage->setViewMode(mode);
    }
}

void MarkdownEditorWindow::refreshAiExtensions()
{
    if (!m_skillRuntime || !m_aiExtensionsPage) {
        return;
    }
    const QStringList directories = workspaceSkillDirectories();
    m_aiExtensionsPage->setWorkspaceSkillDirectories(directories);
    m_aiExtensionsPage->refresh();
}

void MarkdownEditorWindow::applyAiExtensionContext()
{
    if (!m_skillRuntime || !m_conversationController) {
        return;
    }
    m_skillRuntime->refresh(workspaceSkillDirectories());
    QString skillContext =
        m_skillRuntime->contextForEnabledSkills();
    const QString resourceCatalog =
        m_skillRuntime->resourceCatalogForEnabledSkills();
    if (!resourceCatalog.isEmpty()) {
        skillContext +=
            tr("\n\n## Available Skill References\n\n"
               "When the selected Skill points to detailed reference "
               "material, call the `nebula_skill_read` tool with one of "
               "these skill/path pairs:\n\n%1")
                .arg(resourceCatalog);
    }
    if (m_novelProject.isValid()) {
        skillContext += QStringLiteral("\n\n");
        skillContext += m_novelProject.aiContext();
    }
    m_conversationController->setSkillContext(skillContext);
    m_mcpToolBridge->refresh();
    m_conversationController->setMcpTools(
        m_mcpToolBridge->toolSpecs());
}

void MarkdownEditorWindow::showNovelWorkbench()
{
    if (!m_novelWorkbenchDock) {
        createNovelWorkbenchDock();
    }
    if (!m_novelWorkbenchDock) {
        return;
    }
    if (m_novelWorkbenchPanel) {
        m_novelWorkbenchPanel->refresh();
    }
    m_novelWorkbenchDock->show();
    m_novelWorkbenchDock->raise();
}

void MarkdownEditorWindow::handleNovelProjectChanged(
    const QString& rootPath)
{
    if (rootPath.isEmpty() || !m_novelProject.isValid()) {
        return;
    }
    QSettings settings(
        QStringLiteral("Nebula"),
        QStringLiteral("Nebula Markdown Editor"));
    settings.setValue(
        QStringLiteral("novel/lastProjectPath"),
        m_novelProject.rootPath());
    settings.sync();
    if (!m_notebookRepository.containsRoot(rootPath)) {
        m_notebookRepository.append(m_novelProject.title(), rootPath);
        saveNotebooks();
        refreshNotebookTree();
    }
    m_skillRuntime->refresh(workspaceSkillDirectories());
    const Nebula::Skills::Skill* projectSkill =
        m_skillRuntime->find(QStringLiteral("novel-project"));
    if (projectSkill && !projectSkill->enabled) {
        QString skillError;
        for (const QString& id : {
                 QStringLiteral("novel-project"),
                 QStringLiteral("novel-showrunner"),
                 QStringLiteral("novel-character-bible"),
                 QStringLiteral("novel-worldbuilding"),
                 QStringLiteral("novel-plot-architecture"),
                 QStringLiteral("novel-chapter-drafting"),
                 QStringLiteral("novel-continuity-review")}) {
            if (m_skillRuntime->find(id)) {
                m_skillRuntime->setEnabled(id, true, &skillError);
            }
        }
    }
    applyAiExtensionContext();
    if (m_novelWorkbenchPanel) {
        m_novelWorkbenchPanel->refresh();
    }
    statusBar()->showMessage(
        tr("小说项目已就绪：%1").arg(m_novelProject.title()),
        3500);
}

void MarkdownEditorWindow::startNovelRun(
    const QString& rootPath,
    const QString& runId,
    const QString& brief)
{
    if (!m_novelProject.isValid()
        || QDir::cleanPath(rootPath)
            != QDir::cleanPath(m_novelProject.rootPath())) {
        QMessageBox::warning(
            this, tr("小说项目不可用"),
            tr("当前小说项目已经关闭或切换，请重新打开后再开始创作。"));
        return;
    }
    if (m_conversationController->isBusy()) {
        QMessageBox::information(
            this, tr("AI 正在工作"),
            tr("请等待当前 AI 请求结束，或先停止当前请求。"));
        return;
    }
    if (!ensureAiRequestConfig()) {
        return;
    }
    m_autoToolContinuationCount = 0;
    if (m_novelWorkbenchPanel) {
        m_novelWorkbenchPanel->setCanContinue(false);
    }
    m_conversationController->createConversation();
    if (const Conversation* conversation =
            m_conversationController->current()) {
        ensureAiConversationTab(true, conversation->id);
    }
    applyAiExtensionContext();

    const QString prompt = tr(
        "开始一次小说创作运行。\n\n"
        "- 项目：%1\n"
        "- Run ID：%2\n"
        "- 本次目标：%3\n\n"
        "执行要求：\n"
        "1. 先调用 `novel_project_summary`，再按本次目标搜索并读取相关双链笔记。\n"
        "2. 明确本次只完成一个可验收阶段，不要把整本小说一次性塞进单个文件。\n"
        "3. 人物、世界、情节、大纲和正文之间使用 `[[双链]]` 关联。\n"
        "4. 新文件或候选改写全部通过 `novel_stage_note` 写入运行沙箱。\n"
        "5. 如发现重复可复用工作流，可用 `novel_stage_skill` 创建纯数据 Skill 候选。\n"
        "6. 完成后调用 `novel_list_stage`，报告生成文件、核心决策、"
        "未解决冲突和仍需用户确认的内容。\n")
                           .arg(
                               m_novelProject.title(),
                               runId,
                               brief);
    m_conversationPanel->setInputText(prompt);
    sendAiMessage();
    if (m_novelWorkbenchPanel) {
        m_novelWorkbenchPanel->refresh();
    }
}

void MarkdownEditorWindow::continueNovelRun()
{
    if (!m_novelProject.isValid()) {
        if (m_novelWorkbenchPanel) {
            m_novelWorkbenchPanel->setCanContinue(false);
        }
        statusBar()->showMessage(
            tr("请先打开对应的小说项目再继续运行。"), 5000);
        return;
    }
    if (!m_conversationController->isToolLimitPaused()) {
        if (m_novelWorkbenchPanel) {
            m_novelWorkbenchPanel->setCanContinue(false);
        }
        return;
    }
    if (m_novelWorkbenchPanel) {
        m_novelWorkbenchPanel->setCanContinue(false);
    }
    if (!m_conversationController->continueAfterToolLimit()) {
        if (m_novelWorkbenchPanel) {
            m_novelWorkbenchPanel->setCanContinue(
                m_conversationController->isToolLimitPaused());
        }
        statusBar()->showMessage(
            tr("无法继续当前 AI 运行。"), 4000);
        return;
    }
    statusBar()->showMessage(
        tr("正在从新的 12 轮工具预算继续执行。"), 5000);
}

void MarkdownEditorWindow::applySkillToCurrentDocument()
{
    const int tabIndex = m_documentWorkspace->currentIndex();
    if (tabIndex < 0
        || tabIndex >= m_documentWorkspace->count()) {
        return;
    }
    DocumentTab* tab = m_documentWorkspace->at(tabIndex);
    if (!tab || tab->type != DocumentTabType::Markdown
        || !tab->document) {
        QMessageBox::information(
            this, tr("AI 处理"),
            tr("请先打开一个 Markdown 文档。"));
        return;
    }
    if (m_layoutMode != LayoutMode::Edit) {
        applyLayoutMode(LayoutMode::Edit);
    }

    m_skillRuntime->refresh(workspaceSkillDirectories());
    QVector<Nebula::Skills::Skill> skills;
    for (const Nebula::Skills::Skill& skill :
         m_skillRuntime->enabledSkills()) {
        if (!skill.editorActions.isEmpty()) {
            Nebula::Skills::Skill prepared = skill;
            prepared.instructions =
                m_skillRuntime->instructionsWithReferences(
                    skill.id, 48000);
            skills.append(prepared);
        }
    }
    if (skills.isEmpty()) {
        QMessageBox::information(
            this, tr("没有可用的文档 Skill"),
            tr("请先在“AI 扩展 > Skills”中启用支持文档处理的 Skill。"));
        return;
    }

    const QString documentText = tab->document->toPlainText();
    const QTextCursor sourceCursor = m_editor->textCursor();
    const int selectionStart =
        qMin(sourceCursor.anchor(), sourceCursor.position());
    const int selectionEnd =
        qMax(sourceCursor.anchor(), sourceCursor.position());
    const QString selection =
        sourceCursor.hasSelection()
        ? sourceCursor.selectedText().replace(
              QChar::ParagraphSeparator, QLatin1Char('\n'))
        : QString();
    m_documentSkillTabId = tab->id;
    m_documentSkillSnapshotHash = QCryptographicHash::hash(
        documentText.toUtf8(), QCryptographicHash::Sha256);
    m_documentSkillSelectionText = selection;
    m_documentSkillSelectionStart = selectionStart;
    m_documentSkillSelectionEnd = selectionEnd;

    m_documentSkillPanel->configure(
        m_conversationController->config(),
        skills,
        tab->title,
        documentText,
        selection,
        tab->filePath.isEmpty()
            ? QUrl::fromLocalFile(
                  QCoreApplication::applicationDirPath()
                  + QLatin1Char('/'))
            : QUrl::fromLocalFile(
                  QFileInfo(tab->filePath).absolutePath()
                  + QLatin1Char('/')));
    m_documentSkillDock->show();
    m_documentSkillDock->raise();
    statusBar()->showMessage(
        tr("已在右侧打开润色停靠窗。"), 2500);
}

void MarkdownEditorWindow::applyDocumentSkillOutput(
    const QString& scope, const QString& markdown)
{
    if (markdown.trimmed().isEmpty()) {
        return;
    }

    DocumentTab* targetTab = m_documentWorkspace->at(
        m_documentWorkspace->indexOfId(m_documentSkillTabId));
    if (!targetTab || !targetTab->document) {
        QMessageBox::warning(
            this, tr("无法应用结果"),
            tr("原文档标签页已经关闭。"));
        return;
    }
    const QByteArray currentHash = QCryptographicHash::hash(
        targetTab->document->toPlainText().toUtf8(),
        QCryptographicHash::Sha256);
    if (currentHash != m_documentSkillSnapshotHash) {
        QMessageBox::warning(
            this, tr("文档已经变化"),
            tr("处理期间文档内容发生了变化，结果未应用。"
               "请重新执行 AI 处理。"));
        return;
    }

    QTextCursor target(targetTab->document);
    if (scope == QStringLiteral("selection")) {
        if (m_documentSkillSelectionStart < 0
            || m_documentSkillSelectionEnd
                > targetTab->document->characterCount()) {
            QMessageBox::warning(
                this, tr("选区已经失效"),
                tr("原选区无法恢复，结果未应用。"));
            return;
        }
        target.setPosition(m_documentSkillSelectionStart);
        target.setPosition(
            m_documentSkillSelectionEnd, QTextCursor::KeepAnchor);
        if (target.selectedText().replace(
                QChar::ParagraphSeparator, QLatin1Char('\n'))
            != m_documentSkillSelectionText) {
            QMessageBox::warning(
                this, tr("选区已经变化"),
                tr("原选区内容与处理时不一致，结果未应用。"));
            return;
        }
    } else {
        target.select(QTextCursor::Document);
    }
    target.beginEditBlock();
    target.insertText(markdown);
    target.endEditBlock();
    m_documentSkillPanel->markApplied();
    if (m_documentWorkspace->currentIndex() >= 0
        && m_documentWorkspace->at(
               m_documentWorkspace->currentIndex())->id
            == m_documentSkillTabId) {
        m_editor->setTextCursor(target);
        m_editor->setFocus();
    }
    schedulePreview();
    statusBar()->showMessage(
        tr("Skill 结果已应用到编辑器。"), 3000);
}

void MarkdownEditorWindow::createAiConversation()
{
    if (m_conversationController->isBusy()
        || !m_conversationController->createConversation()) {
        return;
    }
    if (const Conversation* current =
            m_conversationController->current()) {
        ensureAiConversationTab(true, current->id);
    }
}

void MarkdownEditorWindow::showAiConversationInTab(
    const QString& conversationId)
{
    if (!m_conversationController->findById(conversationId)
        || !m_conversationController->selectConversation(
            conversationId)) {
        return;
    }
    if (m_novelProject.isValid()) {
        const Conversation* conversation =
            m_conversationController->current();
        QString prompt;
        if (conversation) {
            for (const ChatMessage& message : conversation->messages) {
                if (message.role == ChatRole::User) {
                    prompt = message.content;
                    break;
                }
            }
        }
        if (prompt.contains(
                tr("项目：%1").arg(m_novelProject.title()))) {
            static const QRegularExpression runPattern(
                QStringLiteral("Run ID[：:]\\s*([A-Za-z0-9._-]+)"));
            const QRegularExpressionMatch match =
                runPattern.match(prompt);
            if (match.hasMatch()) {
                QString runError;
                if (m_novelProject.resumeRun(
                        match.captured(1), &runError)
                    && m_novelWorkbenchPanel) {
                    m_novelWorkbenchPanel->refresh();
                }
            }
        }
    }
    const int tabIndex =
        ensureAiConversationTab(true, conversationId);
    if (tabIndex >= 0) {
        m_documentWorkspace->at(tabIndex)->conversationId = conversationId;
        refreshAiTranscript(true);
    }
}

QString MarkdownEditorWindow::buildAiTranscript(
    const Conversation& conversation) const
{
    return AiTranscriptBuilder::build(conversation);
}

void MarkdownEditorWindow::refreshAiTranscript(bool follow)
{
    const Conversation* conversation = currentAiConversation();
    if (!conversation) {
        return;
    }
    const QString transcript = buildAiTranscript(*conversation);
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        DocumentTab* tab = m_documentWorkspace->at(index);
        if (tab->type != DocumentTabType::AiConversation) {
            continue;
        }
        tab->conversationId = conversation->id;
        m_switchingDocument = true;
        tab->document->setPlainText(transcript);
        m_switchingDocument = false;
        tab->savedContent = transcript;
        tab->dirty = false;
        m_documentTabsController->updateTab(index);
        if (index == m_documentWorkspace->currentIndex()) {
            m_documentWorkspace->setCurrentSavedContent(transcript);
            m_documentWorkspace->setCurrentDirty(false);
            if (follow) {
                QTextCursor cursor(tab->document);
                cursor.movePosition(QTextCursor::End);
                m_editor->setTextCursor(cursor);
                m_editor->ensureCursorVisible();
                tab->cursorPosition = cursor.position();
            }
            updateDocumentStatus();
            renderPreview();
        }
    }
}

Conversation* MarkdownEditorWindow::currentAiConversation()
{
    return m_conversationController->current();
}

bool MarkdownEditorWindow::ensureAiRequestConfig()
{
    m_aiConfig = SharedAiConfig::load();
    const QUrl endpoint =
        normalizedChatEndpoint(m_aiConfig.endpoint);
    if (!endpoint.isValid() || endpoint.host().isEmpty()
        || (endpoint.scheme() != QStringLiteral("http")
            && endpoint.scheme() != QStringLiteral("https"))) {
        QMessageBox::warning(
            this, tr("AI 接口未配置"),
            tr("请先在主程序的“设置与模型”中填写有效的接口地址。"));
        return false;
    }
    m_aiConfig.endpoint = endpoint;
    m_conversationController->setConfig(m_aiConfig);
    if (m_aiConfig.provider == QStringLiteral("deepseek")
        && effectiveApiKey(m_aiConfig).isEmpty()) {
        QMessageBox::warning(
            this, tr("需要 API Key"),
            tr("DeepSeek 请求需要 API Key。请先在主程序中配置，"
               "或设置 DEEPSEEK_API_KEY 环境变量后重启。"));
        return false;
    }
    return true;
}

void MarkdownEditorWindow::sendAiMessage()
{
    if (m_conversationController->isBusy()) {
        return;
    }
    if (m_conversationController->isToolLimitPaused()) {
        if (m_novelWorkbenchPanel) {
            m_novelWorkbenchPanel->setCanContinue(true);
        }
        statusBar()->showMessage(
            tr("当前运行已暂停，请点击“继续上次 AI 运行”。"),
            5000);
        return;
    }
    const QString text =
        m_conversationPanel->inputText().trimmed();
    if (text.isEmpty() || !ensureAiRequestConfig()) {
        return;
    }
    m_autoToolContinuationCount = 0;
    applyAiExtensionContext();
    ConversationSendError sendError = ConversationSendError::None;
    const bool started =
        m_conversationController->send(text, &sendError);
    if (!started && sendError != ConversationSendError::StartFailed) {
        return;
    }
    m_conversationPanel->clearInput();
    if (const Conversation* conversation =
            m_conversationController->current()) {
        ensureAiConversationTab(true, conversation->id);
    }
    refreshAiTranscript(true);
}

void MarkdownEditorWindow::loadNotebooks()
{
    StartupTrace::mark(QStringLiteral("notebooks.load.begin"));
    QString error;
    if (!m_notebookRepository.load(tr("我的笔记"), &error)
        && !error.isEmpty()) {
        statusBar()->showMessage(
            tr("知识库加载失败：%1").arg(error), 5000);
    }
    StartupTrace::mark(QStringLiteral("notebooks.repository.loaded"));
    refreshNotebookTree();
    StartupTrace::mark(
        QStringLiteral("notebooks.tree.refresh_scheduled"));
}

void MarkdownEditorWindow::saveNotebooks()
{
    QString error;
    if (!m_notebookRepository.save(&error) && !error.isEmpty()) {
        statusBar()->showMessage(
            tr("知识库保存失败：%1").arg(error), 5000);
    }
}

void MarkdownEditorWindow::refreshNotebookTree()
{
    if (m_notebookPanel) {
        m_notebookPanel->refreshAsync(
            m_notebookRepository.notebooks());
    }
    const DocumentTab* current =
        m_documentWorkspace
            ? m_documentWorkspace->at(
                  m_documentWorkspace->currentIndex())
            : nullptr;
    if (current
        && current->type == DocumentTabType::RelationshipGraph) {
        refreshRelationshipGraph();
    }
    if (current
        && current->type == DocumentTabType::AiExtensions) {
        refreshAiExtensions();
    }
    scheduleLinkRelations();
}

void MarkdownEditorWindow::updateDocumentPathsAfterRename(
    const QString& oldPath, const QString& newPath, bool directory)
{
    if (!m_documentWorkspace->updatePaths(
            oldPath, newPath, directory)) {
        return;
    }
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        m_documentTabsController->updateTab(index);
    }
    if (DocumentTab* current =
            m_documentWorkspace->at(
                m_documentWorkspace->currentIndex())) {
        m_documentWorkspace->setCurrentFilePath(current->filePath);
        configureDocumentHighlighter(current);
        m_highlighter = current->highlighter;
        m_htmlHighlighter = current->htmlHighlighter;
        applyHighlighterTheme();
    }
    updateWindowTitle();
    m_documentTabsController->refreshOpenDocuments();
    schedulePreview();
}

void MarkdownEditorWindow::detachDocumentsUnderPath(
    const QString& path, bool directory)
{
    const bool detached =
        m_documentWorkspace->detachPath(path, directory);
    if (!detached) {
        return;
    }
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        m_documentTabsController->updateTab(index);
    }
    if (const DocumentTab* current =
            m_documentWorkspace->at(
                m_documentWorkspace->currentIndex())) {
        m_documentWorkspace->setCurrentFilePath(current->filePath);
        m_documentWorkspace->setCurrentSavedContent(QString());
        m_documentWorkspace->setCurrentDirty(true);
    }
    updateWindowTitle();
    m_documentTabsController->refreshOpenDocuments();
    schedulePreview();
    statusBar()->showMessage(
        tr("相关标签页仍保留在编辑器中，但已解除原文件路径。"),
        4000);
}

void MarkdownEditorWindow::openDroppedMarkdownFiles(
    const QMimeData* mimeData)
{
    const QStringList filePaths =
        DocumentDropTarget::supportedFilePaths(mimeData);
    int openedCount = 0;
    for (const QString& filePath : filePaths) {
        if (openMarkdownFile(filePath)) {
            ++openedCount;
        }
    }
    if (openedCount > 1) {
        statusBar()->showMessage(
            tr("已打开 %1 个文档").arg(openedCount), 3000);
    }
}
