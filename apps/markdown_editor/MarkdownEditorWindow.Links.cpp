#include "MarkdownEditorWindow.h"

#include "MarkdownTextEdit.h"
#include "document/DocumentTypes.h"
#include "editor/LiveEditorController.h"
#include "links/LinkRelationsPanel.h"
#include "links/MarkdownRelationsController.h"
#include "preview/PreviewCoordinator.h"
#include "ui/DockChrome.h"

#include <QDockWidget>
#include <QDir>
#include <QFileInfo>
#include <QSignalBlocker>
#include <QStatusBar>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>

namespace {
QString relationPathKey(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    const QString normalized = QDir::cleanPath(
        QDir::fromNativeSeparators(
            canonical.isEmpty()
                ? info.absoluteFilePath() : canonical));
#ifdef Q_OS_WIN
    return normalized.toLower();
#else
    return normalized;
#endif
}
}

void MarkdownEditorWindow::createRelationDocks()
{
    m_relationsController =
        new MarkdownRelationsController(this);
    connect(m_relationsController,
            &MarkdownRelationsController::scanStarted,
            this, [this] {
                if (m_backlinksDock && m_backlinksDock->isVisible()
                    && m_backlinksPanel) {
                    const DocumentTab* tab =
                        activeDocumentTab();
                    if (tab) {
                        m_backlinksPanel->setLoading(
                            tab->filePath, tab->title);
                    }
                }
                if (m_outlinksDock && m_outlinksDock->isVisible()
                    && m_outlinksPanel) {
                    const DocumentTab* tab =
                        activeDocumentTab();
                    if (tab) {
                        m_outlinksPanel->setLoading(
                            tab->filePath, tab->title);
                    }
                }
            });
    connect(m_relationsController,
            &MarkdownRelationsController::relationsReady,
            this, &MarkdownEditorWindow::handleLinkRelations);

    const auto createDock =
        [this](const QString& title,
               const QString& objectName,
               LinkRelationsPanel::Direction direction)
            -> QPair<QDockWidget*, LinkRelationsPanel*> {
        auto* dock = new QDockWidget(title, this);
        dock->setObjectName(objectName);
        dock->setAllowedAreas(Qt::RightDockWidgetArea);
        dock->setFeatures(
            QDockWidget::DockWidgetClosable
            | QDockWidget::DockWidgetMovable
            | QDockWidget::DockWidgetFloatable);
        dock->setMinimumWidth(270);
        hideDockTitleBar(dock);
        auto* panel = new LinkRelationsPanel(direction, dock);
        dock->setWidget(panel);
        connect(
            panel, &LinkRelationsPanel::referenceActivated,
            this, &MarkdownEditorWindow::navigateRelationReference);
        connect(
            panel, &LinkRelationsPanel::fileOpenRequested,
            this, &MarkdownEditorWindow::openMarkdownFile);
        connect(
            panel, &LinkRelationsPanel::revealPathRequested,
            this, &MarkdownEditorWindow::openPathLocation);
        return {dock, panel};
    };

    const auto backlinks = createDock(
        tr("反链"), QStringLiteral("BacklinksDock"),
        LinkRelationsPanel::Direction::Backlinks);
    m_backlinksDock = backlinks.first;
    m_backlinksPanel = backlinks.second;
    const auto outlinks = createDock(
        tr("出链"), QStringLiteral("OutlinksDock"),
        LinkRelationsPanel::Direction::Outlinks);
    m_outlinksDock = outlinks.first;
    m_outlinksPanel = outlinks.second;

    addDockWidget(Qt::RightDockWidgetArea, m_backlinksDock);
    addDockWidget(Qt::RightDockWidgetArea, m_outlinksDock);
    if (QDockWidget* openDocuments =
            findChild<QDockWidget*>(
                QStringLiteral("OpenDocumentsDock"))) {
        tabifyDockWidget(openDocuments, m_backlinksDock);
    }
    if (m_backlinksDock) {
        tabifyDockWidget(m_backlinksDock, m_outlinksDock);
    }

    connect(m_backlinksDock, &QDockWidget::visibilityChanged,
            this, [this](bool visible) {
                syncRightDockAction();
                if (!m_backlinksButton) {
                    return;
                }
                const QSignalBlocker blocker(m_backlinksButton);
                m_backlinksButton->setChecked(visible);
                if (visible) {
                    scheduleLinkRelations();
                }
            });
    connect(m_outlinksDock, &QDockWidget::visibilityChanged,
            this, [this](bool visible) {
                syncRightDockAction();
                if (!m_outlinksButton) {
                    return;
                }
                const QSignalBlocker blocker(m_outlinksButton);
                m_outlinksButton->setChecked(visible);
                if (visible) {
                    scheduleLinkRelations();
                }
            });

    m_backlinksDock->hide();
    m_outlinksDock->hide();
    syncRightDockAction();
    updateLinkRelationAvailability();
    scheduleLinkRelations();
    QTimer::singleShot(1800, this, [this] {
        if (!m_relationsController
            || (m_backlinksDock
                && m_backlinksDock->isVisible())
            || (m_outlinksDock
                && m_outlinksDock->isVisible())) {
            return;
        }
        const DocumentTab* tab =
            activeDocumentTab();
        const bool markdown =
            tab && tab->type == DocumentTabType::Markdown;
        m_relationsController->request(
            notebookRootPaths(),
            markdown ? tab->filePath : QString(),
            markdown ? tab->title : QString(),
            markdown ? tab->document->toPlainText()
                     : QString());
    });
}

void MarkdownEditorWindow::showBacklinksDock(bool visible)
{
    if (!m_backlinksDock) {
        return;
    }
    if (!visible) {
        showRightDock(m_backlinksDock, false);
        return;
    }
    if (!m_backlinksButton || !m_backlinksButton->isEnabled()) {
        if (m_backlinksButton) {
            const QSignalBlocker blocker(m_backlinksButton);
            m_backlinksButton->setChecked(false);
        }
        return;
    }
    showRightDock(m_backlinksDock, true);
    scheduleLinkRelations();
}

void MarkdownEditorWindow::showOutlinksDock(bool visible)
{
    if (!m_outlinksDock) {
        return;
    }
    if (!visible) {
        showRightDock(m_outlinksDock, false);
        return;
    }
    if (!m_outlinksButton || !m_outlinksButton->isEnabled()) {
        if (m_outlinksButton) {
            const QSignalBlocker blocker(m_outlinksButton);
            m_outlinksButton->setChecked(false);
        }
        return;
    }
    showRightDock(m_outlinksDock, true);
    scheduleLinkRelations();
}

void MarkdownEditorWindow::scheduleLinkRelations()
{
    updateLinkRelationAvailability();
    const DocumentTab* tab =
        activeDocumentTab();
    if (!tab || tab->type != DocumentTabType::Markdown
        || (!m_backlinksDock->isVisible()
            && !m_outlinksDock->isVisible())) {
        if (m_relationsController) {
            m_relationsController->cancel();
        }
        return;
    }
    if (m_backlinksDock->isVisible()
        && m_backlinksPanel) {
        m_backlinksPanel->setLoading(
            tab->filePath, tab->title);
    }
    if (m_outlinksDock->isVisible()
        && m_outlinksPanel) {
        m_outlinksPanel->setLoading(
            tab->filePath, tab->title);
    }
    m_relationsController->request(
        notebookRootPaths(),
        tab->filePath,
        tab->title,
        tab->document->toPlainText());
}

void MarkdownEditorWindow::updateLinkRelationAvailability()
{
    const DocumentTab* tab =
        activeDocumentTab();
    const bool enabled =
        tab && tab->type == DocumentTabType::Markdown;
    if (m_backlinksButton) {
        m_backlinksButton->setEnabled(enabled);
    }
    if (m_outlinksButton) {
        m_outlinksButton->setEnabled(enabled);
    }
    if (!enabled) {
        if (m_backlinksDock) {
            showRightDock(m_backlinksDock, false);
        }
        if (m_outlinksDock) {
            showRightDock(m_outlinksDock, false);
        }
    }
}

void MarkdownEditorWindow::handleLinkRelations(
    const MarkdownRelationsResult& result)
{
    const DocumentTab* tab =
        activeDocumentTab();
    if (!tab
        || relationPathKey(tab->filePath)
            != relationPathKey(result.currentPath)) {
        return;
    }
    if (m_backlinksDock && m_backlinksDock->isVisible()
        && m_backlinksPanel) {
        m_backlinksPanel->setRelations(result);
    }
    if (m_outlinksDock && m_outlinksDock->isVisible()
        && m_outlinksPanel) {
        m_outlinksPanel->setRelations(result);
    }
}

void MarkdownEditorWindow::navigateRelationReference(
    const QString& path,
    const QString& fragment,
    int line,
    bool backlink)
{
    if (line <= 0) {
        return;
    }
    if (backlink
        && (path.isEmpty() || !openMarkdownFile(path))) {
        return;
    }

    const bool secondaryActive =
        m_activeView == DocumentView::Secondary;
    const LayoutMode activeMode = secondaryActive
        ? m_secondaryLayoutMode : m_layoutMode;
    MarkdownTextEdit* editor = activeTextEditor();
    PreviewCoordinator* preview = secondaryActive
        ? m_secondaryPreviewCoordinator
        : m_previewCoordinator;
    if (!editor) {
        return;
    }

    if (!secondaryActive
        && activeMode == LayoutMode::Live) {
        if (ensureLiveEditor() && m_liveEditor) {
            m_liveEditor->scrollToSourceLine(
                line, m_editor->blockCount());
            showStatusMessage(
                tr("已在 Live Editor 定位到第 %1 行")
                    .arg(line),
                1800);
        }
        return;
    }
    if (activeMode == LayoutMode::Preview) {
        if (!secondaryActive && m_previewStale) {
            renderPreview();
        }
        if (preview) {
            preview->scrollToSourceLine(
                line, editor->blockCount());
        }
        showStatusMessage(
            tr("已在预览中定位到第 %1 行").arg(line),
            1800);
        return;
    }

    QTextBlock block =
        editor->document()->findBlockByNumber(line - 1);
    if (!block.isValid()) {
        block = editor->document()->lastBlock();
    }
    if (block.isValid()) {
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::EndOfBlock);
        editor->setTextCursor(cursor);
        editor->centerCursor();
        editor->setFocus();
    }
    if (activeMode == LayoutMode::Split) {
        if (!secondaryActive && m_previewStale) {
            renderPreview();
        }
        if (preview) {
            preview->scrollToSourceLine(
                line, editor->blockCount());
        }
        showStatusMessage(
            tr("已在源码和预览中定位到第 %1 行").arg(line),
            1800);
    }
    Q_UNUSED(fragment);
}
