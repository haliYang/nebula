#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>

namespace Nebula::Extensions {

enum class Source {
    BuiltIn,
    User
};

struct ExtensionFileType {
    QString extension;
    QString name;
};

struct ExtensionCommand {
    QString id;
    QString label;
    QStringList contexts;
    QString availability;
};

struct ExtensionMenu {
    QString location;
    QString command;
};

struct Extension {
    QString id;
    QString name;
    QString version;
    QString description;
    QString publisher;
    QString minimumEditorVersion;
    QString directory;
    QString entry;
    QString icon;
    QStringList permissions;
    QStringList categories;
    QVector<ExtensionFileType> fileTypes;
    QVector<ExtensionCommand> commands;
    QVector<ExtensionMenu> menus;
    Source source = Source::BuiltIn;
    bool enabled = true;
    bool removable = false;
};

class Runtime final : public QObject
{
    Q_OBJECT

public:
    Runtime(
        QString builtInDirectory,
        QString userDirectory,
        QString dataDirectory,
        QString stateFile,
        QObject* parent = nullptr);

    const QVector<Extension>& extensions() const;
    const Extension* find(const QString& id) const;
    QVector<Extension> enabledExtensions() const;

    bool refresh(QString* error = nullptr);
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
    bool removeExtension(
        const QString& id,
        QString* error = nullptr);
    bool setEnabled(
        const QString& id,
        bool enabled,
        QString* error = nullptr);

    QUrl entryUrl(const QString& id) const;
    QString dataDirectoryFor(const QString& id) const;
    QString userDirectory() const;
    void addBuiltInDirectory(const QString& directory);
    static QString sourceLabel(Source source);
    static int compareVersions(
        const QString& left,
        const QString& right);

signals:
    void extensionsChanged();

private:
    bool loadEnabledState(QString* error = nullptr);
    bool saveEnabledState(QString* error = nullptr) const;
    bool scanDirectory(
        const QString& directory,
        Source source,
        QHash<QString, Extension>* extensions,
        QString* error) const;
    bool installBundle(
        const QByteArray& bundle,
        const QString& expectedId,
        bool allowUpdate,
        QString* error);
    bool installDirectory(
        const QString& sourceDirectory,
        const QString& expectedId,
        bool allowUpdate,
        QString* error);
    bool copyExtensionDirectory(
        const QString& sourceDirectory,
        const QString& destinationDirectory,
        QString* error) const;

    QStringList m_builtInDirectories;
    QString m_userDirectory;
    QString m_dataDirectory;
    QString m_stateFile;
    QVector<Extension> m_extensions;
    QStringList m_disabledIds;
};

} // namespace Nebula::Extensions
