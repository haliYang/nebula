#pragma once

#include "NotebookRepository.h"

#include <QSet>
#include <QWidget>

class QAction;
template <typename T>
class QFutureWatcher;
class QToolBar;
class QTreeWidget;
class QTreeWidgetItem;

class NotebookPanel final : public QWidget
{
    Q_OBJECT

public:
    enum class NodeType {
        Notebook = 1,
        Folder = 2,
        Note = 3
    };
    Q_ENUM(NodeType)

    struct TreeEntry {
        QString name;
        QString path;
        NodeType type = NodeType::Note;
        QVector<TreeEntry> children;
    };

    explicit NotebookPanel(QWidget* parent = nullptr);

    void setActions(const QVector<QAction*>& actions);
    void refresh(const QVector<NotebookInfo>& notebooks);
    void refreshAsync(const QVector<NotebookInfo>& notebooks);
    QString selectedDirectory(const QString& fallback = QString()) const;
    void selectPath(const QString& path);

signals:
    void openNoteRequested(const QString& path);
    void importNotesRequested();
    void importFolderRequested();
    void createFolderRequested();
    void createNoteRequested();
    void refreshRequested();
    void openLocationRequested(const QString& path);
    void renameRequested(const QString& path, NodeType type);
    void deleteRequested(const QString& path, NodeType type);

private:
    static QVector<TreeEntry> scanNotebooks(
        const QVector<NotebookInfo>& notebooks);
    void applyTreeEntries(
        const QVector<TreeEntry>& entries,
        const QString& selectedPath);
    QTreeWidgetItem* findPath(const QString& path) const;
    void captureExpansionState();
    void saveExpansionState();
    void setItemExpanded(QTreeWidgetItem* item, bool expanded);
    void setAllExpanded(bool expanded);
    void showContextMenu(const QPoint& position);

    QToolBar* m_actionBar = nullptr;
    QTreeWidget* m_tree = nullptr;
    QSet<QString> m_expandedPaths;
    QFutureWatcher<QVector<TreeEntry>>* m_refreshWatcher = nullptr;
    quint64 m_refreshSerial = 0;
    bool m_hasSavedExpansionState = false;
};
