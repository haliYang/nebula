#pragma once

#include "DocumentWorkspace.h"

#include <QObject>

class ConversationController;
class ClosableListWidget;
class QDockWidget;
class QMainWindow;
class QTabBar;

class DocumentTabsController final : public QObject
{
    Q_OBJECT

public:
    DocumentTabsController(
        DocumentWorkspace* workspace,
        ConversationController* conversations,
        QMainWindow* window,
        QWidget* tabParent,
        QObject* parent = nullptr);

    QTabBar* tabBar() const;
    QDockWidget* openDocumentsDock() const;

    void addTab(int index);
    void removeTab(int index);
    void updateTab(int index);
    void refreshIcons();
    void refreshOpenDocuments();
    void selectTab(int index, bool notify = true);
    void setOpenDocumentsVisible(bool visible);

signals:
    void activateRequested(int index);
    void closeRequested(int index);
    void closeAllRequested();
    void closeOthersRequested(int keepIndex);
    void closeLeftRequested(int index);
    void closeRightRequested(int index);
    void openPathRequested(const QString& path);
    void visibilityChanged(bool visible);
    void reordered();

private:
    QString tabToolTip(const DocumentWorkspace::Tab& tab) const;
    void showTabContextMenu(const QPoint& position);
    void showOpenDocumentsContextMenu(
        int row, const QPoint& position);
    int targetTabAt(const QPoint& position) const;

    DocumentWorkspace* m_workspace = nullptr;
    ConversationController* m_conversations = nullptr;
    QMainWindow* m_window = nullptr;
    QTabBar* m_tabs = nullptr;
    QDockWidget* m_dock = nullptr;
    ClosableListWidget* m_list = nullptr;
    bool m_refreshing = false;
};
