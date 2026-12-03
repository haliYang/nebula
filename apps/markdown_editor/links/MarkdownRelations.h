#pragma once

#include <atomic>
#include <memory>

#include <QString>
#include <QStringList>
#include <QVector>

struct MarkdownRelationReference
{
    QString sourcePath;
    QString targetPath;
    QString label;
    QString fragment;
    int line = 0;
    bool resolved = true;
    bool wikiLink = false;
};

struct MarkdownRelationEntry
{
    QString sourcePath;
    QString targetPath;
    QString notePath;
    QString title;
    QString label;
    QString fragment;
    int line = 0;
    int occurrences = 1;
    bool resolved = true;
    bool wikiLink = false;
    QVector<MarkdownRelationReference> references;
};

struct MarkdownRelationsResult
{
    QString currentPath;
    QString currentTitle;
    QVector<MarkdownRelationEntry> backlinks;
    QVector<MarkdownRelationEntry> outlinks;
    int scannedNotes = 0;
    int parsedNotes = 0;
    int reusedNotes = 0;
    bool cancelled = false;

    int unresolvedOutlinks() const
    {
        int count = 0;
        for (const MarkdownRelationEntry& entry : outlinks) {
            if (!entry.resolved) {
                ++count;
            }
        }
        return count;
    }
};

class MarkdownRelationsIndex final
{
public:
    MarkdownRelationsIndex();
    ~MarkdownRelationsIndex();

    MarkdownRelationsIndex(const MarkdownRelationsIndex&) = delete;
    MarkdownRelationsIndex& operator=(
        const MarkdownRelationsIndex&) = delete;
    MarkdownRelationsIndex(MarkdownRelationsIndex&&) = delete;
    MarkdownRelationsIndex& operator=(
        MarkdownRelationsIndex&&) = delete;

    MarkdownRelationsResult refresh(
        const QStringList& rootPaths,
        const QString& currentPath,
        const QString& currentTitle,
        const QString& currentContent,
        const std::shared_ptr<std::atomic_bool>& cancelled = {});

private:
    struct Data;
    std::unique_ptr<Data> m_data;
};

MarkdownRelationsResult collectMarkdownRelations(
    const QStringList& rootPaths,
    const QString& currentPath,
    const QString& currentTitle,
    const QString& currentContent);
