#pragma once

#include "DocumentWorkspace.h"

#include <QIcon>
#include <QObject>
#include <QSet>
#include <QVector>

class ConversationController;
class ClosableListWidget;
class QDockWidget;
class QMainWindow;
class QMenu;
class QTabBar;
class QToolButton;
class QWidget;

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
    QWidget* tabStrip() const;
    QToolButton* newTabButton() const;
    QToolButton* overflowButton() const;
    QDockWidget* openDocumentsDock() const;
    static QTabBar* createTabBar(
        QWidget* parent,
        const QString& objectName);
    static QToolButton* createTabCloseButton(
        QWidget* parent, bool dirty = false);
    static void updateTabCloseButton(
        QToolButton* button, bool dirty);
    static QIcon tabIcon(const DocumentWorkspace::Tab& tab);
    static void refreshTabBarTheme(QTabBar* tabBar);
    void setAvailableWidth(int width);
    void setHiddenTabIds(const QSet<quint64>& tabIds);
    void populateTabContextMenu(QMenu& menu, int index);

    void addTab(int index);
    void removeTab(int index);
    void updateTab(int index);
    void refreshTabs();
    void refreshIcons();
    void refreshOpenDocuments();
    void selectTab(int index, bool notify = true);
    void setOpenDocumentsVisible(bool visible);

signals:
    void activateRequested(int index);
    void closeRequested(int index);
    void closeAllRequested();
    void newTabRequested();
    void closeOthersRequested(int keepIndex);
    void closeLeftRequested(int index);
    void closeRightRequested(int index);
    void moveToOtherViewRequested(int index);
    void saveAsRequested(int index);
    void exportHtmlRequested(int index);
    void exportPdfRequested(int index);
    void exportWordRequested(int index);
    void openPathRequested(const QString& path);
    void renameFileRequested(int index);
    void deleteFileRequested(int index);
    void visibilityChanged(bool visible);
    void reordered();

private:
    int visibleIndexForWorkspace(int index) const;
    int workspaceIndexForVisible(int index) const;
    void rebuildVisibleTabs(int preferredIndex = -1);
    void rebuildOverflowMenu();
    QString tabToolTip(const DocumentWorkspace::Tab& tab) const;
    void showTabContextMenu(const QPoint& position);
    void showOpenDocumentsContextMenu(
        int row, const QPoint& globalPosition);
    int targetTabAt(const QPoint& position) const;

    DocumentWorkspace* m_workspace = nullptr;
    ConversationController* m_conversations = nullptr;
    QMainWindow* m_window = nullptr;
    QWidget* m_tabStrip = nullptr;
    QTabBar* m_tabs = nullptr;
    QToolButton* m_newTabButton = nullptr;
    QToolButton* m_overflowButton = nullptr;
    QMenu* m_overflowMenu = nullptr;
    QDockWidget* m_dock = nullptr;
    ClosableListWidget* m_list = nullptr;
    QVector<int> m_visibleWorkspaceIndices;
    QSet<quint64> m_hiddenTabIds;
    int m_availableWidth = 0;
    bool m_refreshing = false;
    bool m_rebuildingTabs = false;
};
