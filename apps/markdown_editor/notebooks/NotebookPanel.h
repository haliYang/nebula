#pragma once

#include "NotebookRepository.h"

#include <QWidget>

class QAction;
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

    explicit NotebookPanel(QWidget* parent = nullptr);

    void setActions(const QVector<QAction*>& actions);
    void refresh(const QVector<NotebookInfo>& notebooks);
    QString selectedDirectory(const QString& fallback = QString()) const;
    void selectPath(const QString& path);

signals:
    void openNoteRequested(const QString& path);
    void createFolderRequested();
    void createNoteRequested();
    void refreshRequested();
    void openLocationRequested(const QString& path);
    void renameRequested(const QString& path, NodeType type);
    void deleteRequested(const QString& path, NodeType type);

private:
    QTreeWidgetItem* findPath(const QString& path) const;
    void showContextMenu(const QPoint& position);

    QToolBar* m_actionBar = nullptr;
    QTreeWidget* m_tree = nullptr;
};
