#include "MarkdownEditorWindow.h"

#include "MarkdownTextEdit.h"
#include "ai/ConversationController.h"
#include "document/DocumentDropTarget.h"
#include "document/DocumentTabsController.h"
#include "document/DocumentTypes.h"
#include "editor/LiveEditorController.h"
#include "preview/PreviewCoordinator.h"
#include "ui/WindowChromeController.h"

#include <nebula/relationship_graph/RelationshipGraph.h>

#include <QAction>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QCursor>
#include <QDockWidget>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFrame>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QResizeEvent>
#include <QShowEvent>
#include <QSplitterHandle>
#include <QStatusBar>
#include <QStyle>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QToolButton>
#include <QWidget>

void MarkdownEditorWindow::closeEvent(QCloseEvent* event)
{
    if (m_layoutMode == LayoutMode::Live && m_liveEditor) {
        m_liveEditor->flush();
        QCoreApplication::processEvents();
    }
    if (m_updateRestartPending) {
        m_conversationController->cancel();
        saveAiConversations();
        saveSession();
        event->accept();
        return;
    }

    const CloseApplicationDecision decision = confirmCloseApplication();
    if (decision == CloseApplicationDecision::Cancel) {
        event->ignore();
        return;
    }

    m_conversationController->cancel();
    saveAiConversations();
    saveSession(
        decision != CloseApplicationDecision::CloseWithoutSaving);
    event->accept();
}

MarkdownEditorWindow::CloseApplicationDecision
MarkdownEditorWindow::confirmCloseApplication()
{
    QStringList dirtyTitles;
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        const DocumentTab* tab = m_documentWorkspace->at(index);
        if (!tab || !tab->dirty) {
            continue;
        }
        const QString title = tab->title.trimmed();
        dirtyTitles.append(title.isEmpty() ? tr("未命名") : title);
    }

    QMessageBox box(this);
    box.setWindowTitle(tr("关闭主程序"));

    if (dirtyTitles.isEmpty()) {
        box.setObjectName(QStringLiteral("CloseApplicationConfirmation"));
        box.setIcon(QMessageBox::Question);
        box.setText(tr("确定要关闭主程序吗？"));
        QPushButton* closeButton = box.addButton(
            tr("关闭"), QMessageBox::AcceptRole);
        closeButton->setObjectName(
            QStringLiteral("CloseApplicationConfirmButton"));
        QPushButton* cancelButton = box.addButton(
            tr("取消"), QMessageBox::RejectRole);
        cancelButton->setObjectName(
            QStringLiteral("CloseApplicationCancelButton"));
        box.setDefaultButton(closeButton);
        box.setEscapeButton(cancelButton);
        box.exec();
        return box.clickedButton() == closeButton
            ? CloseApplicationDecision::Close
            : CloseApplicationDecision::Cancel;
    }

    box.setObjectName(
        QStringLiteral("UnsavedDocumentsCloseConfirmation"));
    box.setIcon(QMessageBox::Warning);
    if (dirtyTitles.size() == 1) {
        box.setText(tr("“%1”有尚未保存的修改。")
                        .arg(dirtyTitles.first()));
    } else {
        box.setText(tr("有 %1 个文档包含尚未保存的修改。")
                        .arg(dirtyTitles.size()));
    }
    box.setInformativeText(tr("是否保存修改并关闭主程序？"));

    QPushButton* saveAndCloseButton = box.addButton(
        tr("保存并关闭"), QMessageBox::AcceptRole);
    saveAndCloseButton->setObjectName(
        QStringLiteral("CloseApplicationSaveButton"));
    QPushButton* discardAndCloseButton = box.addButton(
        tr("不保存并关闭"), QMessageBox::DestructiveRole);
    discardAndCloseButton->setObjectName(
        QStringLiteral("CloseApplicationDiscardButton"));
    QPushButton* cancelButton = box.addButton(
        tr("取消"), QMessageBox::RejectRole);
    cancelButton->setObjectName(
        QStringLiteral("CloseApplicationCancelButton"));
    box.setDefaultButton(saveAndCloseButton);
    box.setEscapeButton(cancelButton);
    box.exec();

    if (box.clickedButton() == saveAndCloseButton) {
        return saveAllModifiedDocuments()
            ? CloseApplicationDecision::Close
            : CloseApplicationDecision::Cancel;
    }
    if (box.clickedButton() == discardAndCloseButton) {
        return CloseApplicationDecision::CloseWithoutSaving;
    }
    return CloseApplicationDecision::Cancel;
}

bool MarkdownEditorWindow::saveAllModifiedDocuments()
{
    for (int index = 0; index < m_documentWorkspace->count(); ++index) {
        const DocumentTab* tab = m_documentWorkspace->at(index);
        if (!tab || !tab->dirty) {
            continue;
        }
        activateDocumentTab(index);
        if (!saveDocument()) {
            return false;
        }
    }
    return true;
}

void MarkdownEditorWindow::changeEvent(QEvent* event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        m_windowChrome->handleChangeEvent();
    }
}

void MarkdownEditorWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    m_windowChrome->handleResizeEvent();
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

void MarkdownEditorWindow::showEvent(QShowEvent* event)
{
    QMainWindow::showEvent(event);
    m_windowChrome->handleShowEvent();
    QTimer::singleShot(
        0, this,
        &MarkdownEditorWindow::updateDocumentTabAlignment);
}

#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool MarkdownEditorWindow::nativeEvent(
    const QByteArray& eventType, void* message, qintptr* result)
#else
bool MarkdownEditorWindow::nativeEvent(
    const QByteArray& eventType, void* message, long* result)
#endif
{
    return m_windowChrome->handleNativeEvent(
               eventType, message, result)
        || QMainWindow::nativeEvent(eventType, message, result);
}
#endif

bool MarkdownEditorWindow::eventFilter(QObject* watched, QEvent* event)
{
    const QEvent::Type eventType = event->type();
    if (eventType == QEvent::FocusIn) {
        QWidget* watchedWidget = qobject_cast<QWidget*>(watched);
        const auto belongsTo = [watchedWidget](QWidget* root) {
            return root
                && (watchedWidget == root
                    || (watchedWidget
                        && root->isAncestorOf(watchedWidget)));
        };
        const bool secondaryFocused =
            belongsTo(m_secondaryView);
        const bool primaryFocused =
            belongsTo(m_primaryViewContainer);
        if (secondaryFocused) {
            setActiveDocumentView(DocumentView::Secondary);
        } else if (primaryFocused) {
            setActiveDocumentView(DocumentView::Primary);
        }
    }
    if (eventType == QEvent::MouseButtonPress) {
        QWidget* watchedWidget = qobject_cast<QWidget*>(watched);
        const auto belongsTo = [watchedWidget](QWidget* root) {
            return root
                && (watchedWidget == root
                    || (watchedWidget
                        && root->isAncestorOf(watchedWidget)));
        };
        if (belongsTo(m_secondaryView)) {
            setActiveDocumentView(DocumentView::Secondary);
        } else if (belongsTo(m_primaryViewContainer)) {
            setActiveDocumentView(DocumentView::Primary);
        }
    }
    if (m_editor
        && (watched == m_editor || watched == m_editor->viewport())
        && eventType == QEvent::MouseButtonPress) {
        const auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton
            && mouseEvent->modifiers().testFlag(Qt::ControlModifier)) {
            const QTextCursor cursor =
                m_editor->cursorForPosition(mouseEvent->pos());
            const QTextBlock block = cursor.block();
            const QVector<Nebula::RelationshipGraph::WikiLink::Reference>
                references = Nebula::RelationshipGraph::WikiLink::parse(
                    block.text());
            const int column = cursor.positionInBlock();
            for (const auto& reference : references) {
                if (column >= reference.start
                    && column <= reference.start + reference.length) {
                    openWikiLink(
                        reference.target, reference.fragment);
                    return true;
                }
            }
            const QVector<
                Nebula::RelationshipGraph::MarkdownLink::Reference>
                documentLinks =
                    Nebula::RelationshipGraph::MarkdownLink::parse(
                        block.text());
            for (const auto& reference : documentLinks) {
                if (column >= reference.start
                    && column <= reference.start + reference.length) {
                    openDocumentLink(reference.target);
                    return true;
                }
            }
        }
    }
    const bool dockBoundaryChanged =
        eventType == QEvent::Resize
        && qobject_cast<QDockWidget*>(watched);
    const bool dockVisibilityChanged =
        (eventType == QEvent::Show
         || eventType == QEvent::Hide)
        && qobject_cast<QDockWidget*>(watched);
    if (dockBoundaryChanged
        || dockVisibilityChanged
        || (eventType == QEvent::Resize
            && watched == m_documentViewSplitter)) {
        scheduleDocumentTabAlignmentUpdate();
    }
    if (eventType == QEvent::MouseMove
        || eventType == QEvent::MouseButtonPress
        || eventType == QEvent::Enter) {
        constexpr int kDockSeparatorHitWidth = 6;
        bool hovered = false;
        QRect highlightGeometry;
        const QPoint cursor = mapFromGlobal(QCursor::pos());
        for (QDockWidget* dock : findChildren<QDockWidget*>()) {
            if (!dock->isVisible() || dock->isFloating()) {
                continue;
            }
            const QRect geometry = dock->geometry();
            switch (dockWidgetArea(dock)) {
            case Qt::LeftDockWidgetArea:
                hovered =
                    qAbs(cursor.x() - geometry.right())
                        <= kDockSeparatorHitWidth
                    && cursor.y() >= geometry.top()
                    && cursor.y() <= geometry.bottom();
                highlightGeometry = QRect(
                    geometry.right(),
                    geometry.top(),
                    2, geometry.height());
                break;
            case Qt::RightDockWidgetArea:
                hovered =
                    qAbs(cursor.x() - geometry.left())
                        <= kDockSeparatorHitWidth
                    && cursor.y() >= geometry.top()
                    && cursor.y() <= geometry.bottom();
                highlightGeometry = QRect(
                    geometry.left() - 1,
                    geometry.top(),
                    2, geometry.height());
                break;
            case Qt::TopDockWidgetArea:
                hovered =
                    qAbs(cursor.y() - geometry.bottom())
                        <= kDockSeparatorHitWidth
                    && cursor.x() >= geometry.left()
                    && cursor.x() <= geometry.right();
                highlightGeometry = QRect(
                    geometry.left(),
                    geometry.bottom(),
                    geometry.width(), 2);
                break;
            case Qt::BottomDockWidgetArea:
                hovered =
                    qAbs(cursor.y() - geometry.top())
                        <= kDockSeparatorHitWidth
                    && cursor.x() >= geometry.left()
                    && cursor.x() <= geometry.right();
                highlightGeometry = QRect(
                    geometry.left(),
                    geometry.top() - 1,
                    geometry.width(), 2);
                break;
            default:
                break;
            }
            if (hovered) {
                break;
            }
        }
        if (m_dockSeparatorHighlight) {
            m_dockSeparatorHighlight->setVisible(hovered);
            if (hovered) {
                m_dockSeparatorHighlight->setGeometry(
                    highlightGeometry);
                m_dockSeparatorHighlight->raise();
            }
        }
        if (property("dockSeparatorHovered").toBool()
            != hovered) {
            setProperty("dockSeparatorHovered", hovered);
            style()->unpolish(this);
            style()->polish(this);
            update();
        }
    }
    if (eventType == QEvent::Enter
        || eventType == QEvent::Leave) {
        if (auto* handle =
                qobject_cast<QSplitterHandle*>(watched)) {
            const bool hovered = eventType == QEvent::Enter;
            handle->setProperty(
                "nebulaSplitterHover", hovered);
            handle->style()->unpolish(handle);
            handle->style()->polish(handle);
            handle->update();
        }
    }
    if (eventType == QEvent::KeyPress) {
        const auto* keyEvent = static_cast<QKeyEvent*>(event);
        // Preview WebEngine/QML widgets can consume Ctrl+S before the
        // window shortcut is dispatched, so handle it as a fallback.
        if (isActiveWindow()
            && keyEvent->modifiers().testFlag(Qt::ControlModifier)
            && !keyEvent->modifiers().testFlag(Qt::AltModifier)
            && !keyEvent->modifiers().testFlag(Qt::ShiftModifier)
            && keyEvent->key() == Qt::Key_S
            && !keyEvent->isAutoRepeat()
            && m_saveAction
            && m_saveAction->isEnabled()) {
            saveDocument();
            return true;
        }
        if (keyEvent->modifiers().testFlag(Qt::ControlModifier)
            && !keyEvent->modifiers().testFlag(Qt::AltModifier)) {
            if (keyEvent->key() == Qt::Key_W
                && !keyEvent->modifiers().testFlag(Qt::ShiftModifier)) {
                closeDocumentTab(
                    m_documentWorkspace->currentIndex());
                return true;
            }
            if (keyEvent->key() == Qt::Key_Tab) {
                activateRelativeTab(
                    keyEvent->modifiers().testFlag(
                        Qt::ShiftModifier) ? -1 : 1);
                return true;
            }
        }
        const DocumentTab* activeTab =
            m_documentWorkspace->at(
                m_documentWorkspace->currentIndex());
        if (activeTab
            && (activeTab->type == DocumentTabType::Html
                || activeTab->type == DocumentTabType::Pdf)
            && keyEvent->modifiers().testFlag(Qt::AltModifier)) {
            if (keyEvent->key() == Qt::Key_Left
                && m_previewCoordinator->canGoBack()) {
                m_previewCoordinator->goBack();
                return true;
            }
            if (keyEvent->key() == Qt::Key_Right
                && m_previewCoordinator->canGoForward()) {
                m_previewCoordinator->goForward();
                return true;
            }
        }
    }
    if (eventType == QEvent::DragEnter
        || eventType == QEvent::DragMove
        || eventType == QEvent::Drop) {
        QWidget* target = qobject_cast<QWidget*>(watched);
        if (target && (target == this || isAncestorOf(target))) {
            auto* dropEvent = static_cast<QDropEvent*>(event);
            if (!DocumentDropTarget::supportedFilePaths(
                    dropEvent->mimeData()).isEmpty()) {
                dropEvent->acceptProposedAction();
                if (eventType == QEvent::Drop) {
                    openDroppedMarkdownFiles(dropEvent->mimeData());
                } else if (eventType == QEvent::DragEnter) {
                    showStatusMessage(
                        tr("松开以在新的标签页中打开文档"), 2000);
                }
                return true;
            }
        }
    }

    if (watched == m_themeMenuButton
        && (event->type() == QEvent::MouseButtonPress
            || event->type() == QEvent::KeyPress)) {
        m_themeSnapshot = grab();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MarkdownEditorWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (!DocumentDropTarget::supportedFilePaths(
            event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        showStatusMessage(
            tr("松开以在新的标签页中打开文档"), 2000);
        return;
    }
    QMainWindow::dragEnterEvent(event);
}

void MarkdownEditorWindow::dragMoveEvent(QDragMoveEvent* event)
{
    if (!DocumentDropTarget::supportedFilePaths(
            event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        return;
    }
    QMainWindow::dragMoveEvent(event);
}

void MarkdownEditorWindow::dropEvent(QDropEvent* event)
{
    if (!DocumentDropTarget::supportedFilePaths(
            event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
        openDroppedMarkdownFiles(event->mimeData());
        return;
    }
    QMainWindow::dropEvent(event);
}
