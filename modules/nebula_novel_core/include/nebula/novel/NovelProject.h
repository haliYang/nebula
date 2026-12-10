#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Nebula::Novel {

struct Note
{
    QString path;
    QString title;
    QString type;
    QString status;
    QStringList aliases;
    QStringList tags;
    qint64 size = 0;
    QByteArray sha256;
};

struct SearchHit
{
    Note note;
    int score = 0;
    QString excerpt;
};

struct Relation
{
    QString path;
    QString label;
    QString fragment;
    QString direction;
    int line = 0;
    int depth = 1;
    bool resolved = true;
};

struct StagedFile
{
    QString path;
    qint64 size = 0;
    QByteArray sha256;
};

class Project final
{
public:
    Project();
    explicit Project(QString rootPath);

    bool create(
        const QString& rootPath,
        const QString& title,
        const QString& premise,
        const QString& genre,
        const QString& audience,
        const QString& targetLength,
        QString* error = nullptr);
    bool load(QString* error = nullptr);
    bool refresh(QString* error = nullptr);

    QString rootPath() const;
    bool isValid() const;
    QString title() const;
    QJsonObject metadata() const;
    const QVector<Note>& notes() const;
    const Note* findNote(const QString& pathOrTitle) const;

    QVector<SearchHit> search(
        const QString& query,
        const QString& type = QString(),
        int limit = 20) const;
    QString read(
        const QString& path,
        int maximumCharacters = 30000,
        QString* error = nullptr) const;
    QVector<Relation> relations(
        const QString& path,
        int depth = 1,
        QString* error = nullptr) const;

    QString summaryMarkdown() const;
    QString aiContext() const;

    bool beginRun(QString* error = nullptr);
    bool resumeRun(const QString& runId, QString* error = nullptr);
    QString activeRunId() const;
    QString activeRunDirectory() const;
    bool activeRunApplied() const;
    QVector<StagedFile> stagedFiles(QString* error = nullptr) const;
    bool stageFile(
        const QString& path,
        const QString& content,
        QString* error = nullptr);
    bool stageSkill(
        const QString& id,
        const QString& name,
        const QString& description,
        const QString& instructions,
        QString* error = nullptr);
    bool applyActiveRun(QString* error = nullptr);

private:
    struct LinkReference
    {
        QString target;
        QString label;
        QString fragment;
        int line = 0;
    };

    QString absolutePathFor(const QString& relativePath) const;
    QString normalizedRelativePath(
        const QString& path,
        bool allowSkillDirectory,
        QString* error) const;
    bool writeInitialProject(
        const QString& premise,
        const QString& genre,
        const QString& audience,
        const QString& targetLength,
        QString* error);
    bool writeRunState(const QJsonObject& state, QString* error) const;
    QJsonObject loadRunState(QString* error = nullptr) const;
    QVector<LinkReference> parseLinks(const QString& markdown) const;
    QString resolveLink(const QString& sourcePath, const QString& target) const;

    QString m_rootPath;
    QString m_title;
    QJsonObject m_metadata;
    QVector<Note> m_notes;
    QString m_activeRunId;
    QJsonObject m_activeRunState;
    bool m_valid = false;
};

} // namespace Nebula::Novel
