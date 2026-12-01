#pragma once

#include "NotebookPanel.h"

#include <QObject>

class NotebookRepository;
class QWidget;

class NotebookWorkflow final : public QObject
{
    Q_OBJECT

public:
    NotebookWorkflow(
        NotebookRepository* repository,
        NotebookPanel* panel,
        QWidget* dialogParent,
        QObject* parent = nullptr);

    void createNotebook();
    void addExistingNotebook();
    void importNotes();
    void importFolder();
    void createFolder();
    void createNote();
    void renameItem(const QString& path, int nodeType);
    void deleteItem(const QString& path, int nodeType);

signals:
    void notebooksChanged();
    void notebooksPageRequested();
    void openNoteRequested(const QString& path);
    void pathRenamed(
        const QString& oldPath,
        const QString& newPath,
        bool directory);
    void pathDeleted(const QString& path, bool directory);
    void statusMessage(const QString& message, int timeout);

private:
    QString selectedDirectory() const;

    NotebookRepository* m_repository = nullptr;
    NotebookPanel* m_panel = nullptr;
    QWidget* m_dialogParent = nullptr;
};
