#include "NotebookRepository.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <utility>

namespace {
QString normalizedRoot(const QString& path)
{
    return QDir(QFileInfo(path).absoluteFilePath()).absolutePath();
}

bool rootsEqual(const QString& left, const QString& right)
{
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity sensitivity = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity sensitivity = Qt::CaseSensitive;
#endif
    return QString::compare(
               normalizedRoot(left), normalizedRoot(right),
               sensitivity) == 0;
}
} // namespace

NotebookRepository::NotebookRepository()
{
    const QString overridePath =
        qEnvironmentVariable("NEBULA_NOTEBOOKS_FILE").trimmed();
    m_metadataPath = overridePath.isEmpty()
        ? QDir(QStandardPaths::writableLocation(
                   QStandardPaths::AppDataLocation))
              .filePath(QStringLiteral("notebooks.json"))
        : overridePath;
    m_defaultRoot =
        QDir(QStandardPaths::writableLocation(
                 QStandardPaths::AppDataLocation))
            .filePath(QStringLiteral("notebooks"));
}

NotebookRepository::NotebookRepository(
    QString metadataPath, QString defaultRootDirectory)
    : m_metadataPath(std::move(metadataPath))
    , m_defaultRoot(std::move(defaultRootDirectory))
{
}

bool NotebookRepository::load(
    const QString& defaultNotebookName, QString* error)
{
    m_notebooks.clear();
    QFile file(m_metadataPath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error && file.exists()) {
            *error = file.errorString();
        }
    } else {
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError) {
            if (error) {
                *error = parseError.errorString();
            }
        } else {
            const QJsonArray notebooks =
                document.object()
                    .value(QStringLiteral("notebooks")).toArray();
            for (const QJsonValue& value : notebooks) {
                const QJsonObject object = value.toObject();
                NotebookInfo notebook;
                notebook.id =
                    object.value(QStringLiteral("id")).toString();
                notebook.name =
                    object.value(QStringLiteral("name")).toString();
                notebook.rootPath =
                    object.value(QStringLiteral("rootPath")).toString();
                if (!notebook.id.isEmpty() && !notebook.name.isEmpty()
                    && QDir(notebook.rootPath).exists()) {
                    m_notebooks.append(notebook);
                }
            }
        }
    }

    if (!m_notebooks.isEmpty()) {
        return true;
    }

    const QString rootPath =
        QDir(defaultNotebookRoot()).filePath(defaultNotebookName);
    if (!QDir().mkpath(rootPath)) {
        if (error) {
            *error = QStringLiteral(
                "Unable to create the default notebook directory.");
        }
        return false;
    }
    append(defaultNotebookName, rootPath);
    return save(error);
}

bool NotebookRepository::save(QString* error)
{
    QJsonArray notebooks;
    for (const NotebookInfo& notebook : m_notebooks) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), notebook.id);
        object.insert(QStringLiteral("name"), notebook.name);
        object.insert(QStringLiteral("rootPath"), notebook.rootPath);
        notebooks.append(object);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("notebooks"), notebooks);

    QDir().mkpath(QFileInfo(m_metadataPath).absolutePath());
    QSaveFile file(m_metadataPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}

const QVector<NotebookInfo>& NotebookRepository::notebooks() const
{
    return m_notebooks;
}

bool NotebookRepository::isEmpty() const
{
    return m_notebooks.isEmpty();
}

QString NotebookRepository::firstRootPath() const
{
    return m_notebooks.isEmpty()
        ? QString() : m_notebooks.first().rootPath;
}

QString NotebookRepository::metadataPath() const
{
    return m_metadataPath;
}

QString NotebookRepository::defaultNotebookRoot() const
{
    return m_defaultRoot;
}

bool NotebookRepository::containsRoot(const QString& rootPath) const
{
    return findRoot(rootPath) != nullptr;
}

const NotebookInfo* NotebookRepository::findRoot(
    const QString& rootPath) const
{
    for (const NotebookInfo& notebook : m_notebooks) {
        if (rootsEqual(notebook.rootPath, rootPath)) {
            return &notebook;
        }
    }
    return nullptr;
}

NotebookInfo* NotebookRepository::findRoot(const QString& rootPath)
{
    for (NotebookInfo& notebook : m_notebooks) {
        if (rootsEqual(notebook.rootPath, rootPath)) {
            return &notebook;
        }
    }
    return nullptr;
}

NotebookInfo NotebookRepository::append(
    const QString& name, const QString& rootPath)
{
    NotebookInfo notebook;
    notebook.id =
        QUuid::createUuid().toString(QUuid::WithoutBraces);
    notebook.name = name;
    notebook.rootPath = normalizedRoot(rootPath);
    m_notebooks.append(notebook);
    return notebook;
}

bool NotebookRepository::removeRoot(const QString& rootPath)
{
    for (int index = 0; index < m_notebooks.size(); ++index) {
        if (rootsEqual(m_notebooks.at(index).rootPath, rootPath)) {
            m_notebooks.removeAt(index);
            return true;
        }
    }
    return false;
}
