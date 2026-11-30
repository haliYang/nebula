#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Nebula::Skills {

enum class Source {
    BuiltIn,
    User,
    Workspace
};

struct EditorAction
{
    QString id;
    QString label;
    QStringList scopes;
    QString output;
    bool write = false;
};

enum class ResourceKind {
    Reference,
    Asset,
    Script,
    Other
};

struct SkillResource
{
    QString path;
    QString title;
    QString description;
    ResourceKind kind = ResourceKind::Other;
    qint64 size = 0;
    QString sha256;
    bool text = false;
};

struct Skill
{
    QString id;
    QString name;
    QString version;
    QString description;
    QString publisher;
    QString minimumEditorVersion;
    QString directory;
    QString instructions;
    QStringList permissions;
    QVector<EditorAction> editorActions;
    QVector<SkillResource> resources;
    Source source = Source::BuiltIn;
    bool enabled = false;
    bool removable = false;
};

class Runtime final : public QObject
{
    Q_OBJECT

public:
    Runtime(
        QString builtInDirectory,
        QString userDirectory,
        QString stateFile,
        QObject* parent = nullptr);

    const QVector<Skill>& skills() const;
    const Skill* find(const QString& id) const;

    bool refresh(
        const QStringList& workspaceSkillDirectories = {},
        QString* error = nullptr);
    bool installFromDirectory(
        const QString& sourceDirectory,
        QString* error = nullptr);
    bool installFromBundle(
        const QByteArray& bundle,
        const QString& expectedId = QString(),
        QString* error = nullptr);
    bool updateFromBundle(
        const QByteArray& bundle,
        const QString& expectedId,
        QString* error = nullptr);
    QVector<SkillResource> resources(
        const QString& skillId) const;
    QString readResource(
        const QString& skillId,
        const QString& relativePath,
        int maximumBytes = 65536,
        QString* error = nullptr) const;
    QString instructionsWithReferences(
        const QString& skillId,
        int maximumCharacters = 48000) const;
    bool removeSkill(
        const QString& id,
        QString* error = nullptr);
    bool setEnabled(
        const QString& id, bool enabled,
        QString* error = nullptr);
    QVector<Skill> enabledSkills() const;
    QString contextForEnabledSkills(
        int maximumCharacters = 24000) const;
    QString resourceCatalogForEnabledSkills(
        int maximumCharacters = 8000) const;

    QString userDirectory() const;
    static QString sourceLabel(Source source);
    static int compareVersions(
        const QString& left, const QString& right);

signals:
    void skillsChanged();

private:
    bool loadEnabledState(QString* error = nullptr);
    bool saveEnabledState(QString* error = nullptr) const;
    bool scanDirectory(
        const QString& directory,
        Source source,
        QHash<QString, Skill>* skills,
        QString* error) const;
    bool copySkillDirectory(
        const QString& sourceDirectory,
        const QString& destinationDirectory,
        QString* error) const;
    bool installBundle(
        const QByteArray& bundle,
        const QString& expectedId,
        bool allowUpdate,
        QString* error);

    QString m_builtInDirectory;
    QString m_userDirectory;
    QString m_stateFile;
    QVector<Skill> m_skills;
    QStringList m_workspaceDirectories;
    QStringList m_enabledIds;
    QString m_lastError;
};

} // namespace Nebula::Skills
