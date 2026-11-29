#pragma once

#include <QString>
#include <QVector>

struct NotebookInfo {
    QString id;
    QString name;
    QString rootPath;
};

class NotebookRepository final
{
public:
    NotebookRepository();
    NotebookRepository(
        QString metadataPath, QString defaultRootDirectory);

    bool load(
        const QString& defaultNotebookName,
        QString* error = nullptr);
    bool save(QString* error = nullptr);

    const QVector<NotebookInfo>& notebooks() const;
    bool isEmpty() const;
    QString firstRootPath() const;
    QString metadataPath() const;
    QString defaultNotebookRoot() const;

    bool containsRoot(const QString& rootPath) const;
    const NotebookInfo* findRoot(const QString& rootPath) const;
    NotebookInfo* findRoot(const QString& rootPath);

    NotebookInfo append(
        const QString& name, const QString& rootPath);
    bool removeRoot(const QString& rootPath);

private:
    QVector<NotebookInfo> m_notebooks;
    QString m_metadataPath;
    QString m_defaultRoot;
};
