#include "nebula/extensions/ExtensionRuntime.h"

#include "nebula/extensions/ExtensionManifest.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace Nebula::Extensions {
namespace {

constexpr qint64 kMaximumBundleBytes = 48 * 1024 * 1024;
constexpr qint64 kMaximumDecodedBytes = 64 * 1024 * 1024;
constexpr int kMaximumExtensionFiles = 500;

QString normalizedDirectory(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    if (path.startsWith(QStringLiteral(":/"))) {
        return QDir::cleanPath(path);
    }
    if (path.startsWith(QStringLiteral("qrc:/"))) {
        return QDir::cleanPath(
            QStringLiteral(":/") + path.mid(5));
    }
    return QDir::cleanPath(
        QDir::fromNativeSeparators(
            QFileInfo(path).absoluteFilePath()));
}

Qt::CaseSensitivity pathCaseSensitivity()
{
#ifdef Q_OS_WIN
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

bool pathInside(
    const QString& candidate,
    const QString& parent)
{
    const QString childPath = normalizedDirectory(candidate);
    const QString parentPath = normalizedDirectory(parent);
    if (childPath.isEmpty() || parentPath.isEmpty()) {
        return false;
    }
    if (QString::compare(
            childPath, parentPath,
            pathCaseSensitivity()) == 0) {
        return true;
    }
    const QString prefix = parentPath.endsWith(QLatin1Char('/'))
        ? parentPath : parentPath + QLatin1Char('/');
    return childPath.startsWith(prefix, pathCaseSensitivity());
}

bool safeRelativePath(const QString& input, QString* normalized)
{
    QString path = input.trimmed();
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (path.startsWith(QStringLiteral("./"))) {
        path.remove(0, 2);
    }
    if (path.isEmpty() || QDir::isAbsolutePath(path)
        || path.contains(QLatin1Char(':'))
        || path.startsWith(QStringLiteral("../"))
        || path.contains(QStringLiteral("/../"))
        || path.endsWith(QStringLiteral("/.."))
        || path == QStringLiteral("..")) {
        return false;
    }
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty() || clean.startsWith(QStringLiteral("../"))
        || clean == QStringLiteral("..")) {
        return false;
    }
    if (normalized) {
        *normalized = clean;
    }
    return true;
}

bool readManifest(
    const QString& directory,
    Extension* extension,
    QString* error)
{
    const QFileInfo manifestInfo(
        QDir(directory).filePath(
            QString::fromLatin1(kExtensionManifestFileName)));
    if (!manifestInfo.isFile()) {
        if (error) {
            *error = QObject::tr(
                "扩展目录必须包含 manifest.json：%1")
                         .arg(directory);
        }
        return false;
    }
    QFile file(manifestInfo.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        if (error) {
            *error = QObject::tr("扩展清单无效：%1")
                         .arg(parseError.errorString());
        }
        return false;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt(1) != 1
        || root.value(QStringLiteral("apiVersion")).toInt(-1)
            != kExtensionApiVersion) {
        if (error) {
            *error = QObject::tr(
                "扩展协议版本不兼容，需要 apiVersion=%1。")
                         .arg(kExtensionApiVersion);
        }
        return false;
    }

    Extension parsed;
    parsed.id =
        root.value(QStringLiteral("id")).toString().trimmed();
    parsed.name =
        root.value(QStringLiteral("name")).toString().trimmed();
    parsed.version =
        root.value(QStringLiteral("version")).toString().trimmed();
    parsed.description =
        root.value(QStringLiteral("description")).toString().trimmed();
    parsed.publisher =
        root.value(QStringLiteral("publisher")).toString().trimmed();
    parsed.minimumEditorVersion =
        root.value(QStringLiteral("minEditorVersion"))
            .toString().trimmed();
    parsed.entry =
        root.value(QStringLiteral("entry")).toString().trimmed();
    parsed.icon =
        root.value(QStringLiteral("icon")).toString().trimmed();
    parsed.directory = normalizedDirectory(directory);

    static const QRegularExpression validId(
        QStringLiteral("^[a-z0-9][a-z0-9._-]{1,79}$"));
    if (!validId.match(parsed.id).hasMatch()) {
        if (error) {
            *error = QObject::tr(
                "扩展 id 只能包含小写字母、数字、点、下划线和连字符。");
        }
        return false;
    }
    if (parsed.name.isEmpty() || parsed.version.isEmpty()) {
        if (error) {
            *error = QObject::tr(
                "扩展的 name 和 version 不能为空。");
        }
        return false;
    }
    if (parsed.entry.isEmpty()) {
        parsed.entry =
            QString::fromLatin1(kExtensionEntryFileName);
    }
    QString safeEntry;
    if (!safeRelativePath(parsed.entry, &safeEntry)) {
        if (error) {
            *error = QObject::tr("扩展入口路径无效。");
        }
        return false;
    }
    parsed.entry = safeEntry;
    const QString entryPath =
        QDir(parsed.directory).filePath(parsed.entry);
    if (!QFileInfo(entryPath).isFile()
        || !pathInside(entryPath, parsed.directory)) {
        if (error) {
            *error = QObject::tr("扩展入口文件不存在：%1")
                         .arg(parsed.entry);
        }
        return false;
    }
    if (!parsed.icon.isEmpty()) {
        QString safeIcon;
        if (!safeRelativePath(parsed.icon, &safeIcon)
            || !QFileInfo(
                    QDir(parsed.directory).filePath(safeIcon))
                    .isFile()) {
            parsed.icon.clear();
        } else {
            parsed.icon = safeIcon;
        }
    }
    for (const QJsonValue& value :
         root.value(QStringLiteral("permissions")).toArray()) {
        const QString permission =
            value.toString().trimmed();
        if (!permission.isEmpty()
            && !parsed.permissions.contains(permission)) {
            parsed.permissions.append(permission);
        }
    }
    for (const QJsonValue& value :
         root.value(QStringLiteral("categories")).toArray()) {
        const QString category =
            value.toString().trimmed();
        if (!category.isEmpty()
            && !parsed.categories.contains(category)) {
            parsed.categories.append(category);
        }
    }
    const QJsonObject contributes =
        root.value(QStringLiteral("contributes")).toObject();
    static const QRegularExpression validSuffix(
        QStringLiteral("^[a-z0-9][a-z0-9._-]{0,31}$"));
    for (const QJsonValue& value :
         contributes.value(QStringLiteral("fileTypes")).toArray()) {
        const QJsonObject object = value.toObject();
        QString suffix =
            object.value(QStringLiteral("extension"))
                .toString().trimmed().toLower();
        if (suffix.startsWith(QLatin1Char('.'))) {
            suffix.remove(0, 1);
        }
        const QString name =
            object.value(QStringLiteral("name"))
                .toString().trimmed();
        if (!validSuffix.match(suffix).hasMatch()
            || name.isEmpty()) {
            continue;
        }
        const bool duplicate = std::any_of(
            parsed.fileTypes.cbegin(), parsed.fileTypes.cend(),
            [&suffix](const ExtensionFileType& existing) {
                return existing.extension == suffix;
            });
        if (!duplicate) {
            parsed.fileTypes.append({suffix, name});
        }
    }
    for (const QJsonValue& value :
         contributes.value(QStringLiteral("commands")).toArray()) {
        const QJsonObject object = value.toObject();
        const QString id =
            object.value(QStringLiteral("id"))
                .toString().trimmed();
        const QString label =
            object.value(QStringLiteral("label"))
                .toString().trimmed();
        if (!validId.match(id).hasMatch() || label.isEmpty()) {
            continue;
        }
        const bool duplicate = std::any_of(
            parsed.commands.cbegin(), parsed.commands.cend(),
            [&id](const ExtensionCommand& existing) {
                return existing.id == id;
            });
        QStringList contexts;
        static const QRegularExpression validContext(
            QStringLiteral(
                "^[a-z0-9-]+(?::[a-z0-9._-]+)?$"));
        for (const QJsonValue& context :
             object.value(QStringLiteral("contexts")).toArray()) {
            const QString value =
                context.toString().trimmed();
            if (validContext.match(value).hasMatch()
                && !contexts.contains(value)) {
                contexts.append(value);
            }
        }
        if (contexts.isEmpty()) {
            contexts.append(QStringLiteral("any"));
        }
        const QString availability =
            object.value(QStringLiteral("availability"))
                .toString().trimmed();
        if (!duplicate) {
            parsed.commands.append(
                {id, label, contexts, availability});
        }
    }
    for (const QJsonValue& value :
         contributes.value(QStringLiteral("menus")).toArray()) {
        const QJsonObject object = value.toObject();
        const QString location =
            object.value(QStringLiteral("location"))
                .toString().trimmed();
        const QString command =
            object.value(QStringLiteral("command"))
                .toString().trimmed();
        if (location != QStringLiteral("more-options")
            || command.isEmpty()) {
            continue;
        }
        const bool commandExists = std::any_of(
            parsed.commands.cbegin(), parsed.commands.cend(),
            [&command](const ExtensionCommand& existing) {
                return existing.id == command;
            });
        if (commandExists) {
            parsed.menus.append({location, command});
        }
    }
    *extension = parsed;
    return true;
}

bool copyDirectoryRecursive(
    const QString& sourceDirectory,
    const QString& destinationDirectory,
    qint64* totalBytes,
    int* fileCount,
    QString* error)
{
    const QFileInfo sourceInfo(sourceDirectory);
    if (!sourceInfo.isDir() || sourceInfo.isSymLink()) {
        if (error) {
            *error = QObject::tr(
                "扩展包目录不存在或是符号链接：%1")
                         .arg(sourceDirectory);
        }
        return false;
    }
    if (!QDir().mkpath(destinationDirectory)) {
        if (error) {
            *error = QObject::tr("无法创建扩展目录：%1")
                         .arg(destinationDirectory);
        }
        return false;
    }
    const QFileInfoList entries =
        QDir(sourceDirectory).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot
                | QDir::Hidden | QDir::System,
            QDir::Name);
    for (const QFileInfo& entry : entries) {
        if (entry.isSymLink()) {
            if (error) {
                *error = QObject::tr(
                    "扩展包不允许包含符号链接：%1")
                             .arg(entry.absoluteFilePath());
            }
            return false;
        }
        const QString destination =
            QDir(destinationDirectory).filePath(entry.fileName());
        if (entry.isDir()) {
            if (!copyDirectoryRecursive(
                    entry.absoluteFilePath(), destination,
                    totalBytes, fileCount, error)) {
                return false;
            }
            continue;
        }
        if (!entry.isFile()) {
            continue;
        }
        ++(*fileCount);
        *totalBytes += entry.size();
        if (*fileCount > kMaximumExtensionFiles
            || *totalBytes > kMaximumDecodedBytes) {
            if (error) {
                *error = QObject::tr(
                    "扩展包超过 500 个文件或 64 MB。");
            }
            return false;
        }
        if (!QFile::copy(
                entry.absoluteFilePath(), destination)) {
            if (error) {
                *error = QObject::tr(
                    "无法复制扩展文件：%1")
                             .arg(entry.absoluteFilePath());
            }
            return false;
        }
    }
    return true;
}

int sourcePriority(Source source)
{
    return source == Source::User ? 1 : 0;
}

} // namespace

Runtime::Runtime(
    QString builtInDirectory,
    QString userDirectory,
    QString dataDirectory,
    QString stateFile,
    QObject* parent)
    : QObject(parent)
    , m_userDirectory(normalizedDirectory(userDirectory))
    , m_dataDirectory(normalizedDirectory(dataDirectory))
    , m_stateFile(std::move(stateFile))
{
    addBuiltInDirectory(builtInDirectory);
    loadEnabledState();
}

const QVector<Extension>& Runtime::extensions() const
{
    return m_extensions;
}

const Extension* Runtime::find(const QString& id) const
{
    const auto it = std::find_if(
        m_extensions.cbegin(), m_extensions.cend(),
        [&id](const Extension& extension) {
            return extension.id == id;
        });
    return it == m_extensions.cend() ? nullptr : &*it;
}

QVector<Extension> Runtime::enabledExtensions() const
{
    QVector<Extension> result;
    for (const Extension& extension : m_extensions) {
        if (extension.enabled) {
            result.append(extension);
        }
    }
    return result;
}

bool Runtime::refresh(QString* error)
{
    QHash<QString, Extension> byId;
    QStringList errors;
    QString scanError;
    for (const QString& directory : m_builtInDirectories) {
        if (!scanDirectory(
                directory, Source::BuiltIn,
                &byId, &scanError)
            && !scanError.isEmpty()) {
            errors.append(scanError);
        }
        scanError.clear();
    }
    if (!m_userDirectory.isEmpty()
        && !scanDirectory(
            m_userDirectory, Source::User,
            &byId, &scanError)
        && !scanError.isEmpty()) {
        errors.append(scanError);
    }

    QVector<Extension> extensions;
    extensions.reserve(byId.size());
    for (auto it = byId.cbegin(); it != byId.cend(); ++it) {
        Extension extension = it.value();
        extension.enabled =
            !m_disabledIds.contains(extension.id);
        extension.removable =
            extension.source == Source::User;
        extensions.append(extension);
    }
    std::sort(
        extensions.begin(), extensions.end(),
        [](const Extension& left, const Extension& right) {
            if (left.source != right.source) {
                return sourcePriority(left.source)
                    > sourcePriority(right.source);
            }
            return QString::localeAwareCompare(
                       left.name, right.name) < 0;
        });
    m_extensions = std::move(extensions);
    if (!errors.isEmpty() && error) {
        *error = errors.join(QLatin1Char('\n'));
    }
    emit extensionsChanged();
    return errors.isEmpty();
}

bool Runtime::installFromDirectory(
    const QString& sourceDirectory,
    QString* error)
{
    if (sourceDirectory.isEmpty()) {
        if (error) {
            *error = tr("请选择扩展目录。");
        }
        return false;
    }
    return installDirectory(
        sourceDirectory, QString(), false, error);
}

bool Runtime::installFromBundle(
    const QByteArray& bundle,
    const QString& expectedId,
    QString* error)
{
    return installBundle(
        bundle, expectedId, false, error);
}

bool Runtime::updateFromBundle(
    const QByteArray& bundle,
    const QString& expectedId,
    QString* error)
{
    if (expectedId.trimmed().isEmpty()) {
        if (error) {
            *error = tr("更新扩展时必须提供预期 ID。");
        }
        return false;
    }
    return installBundle(
        bundle, expectedId, true, error);
}

bool Runtime::removeExtension(
    const QString& id,
    QString* error)
{
    const Extension* extension = find(id);
    if (!extension || !extension->removable) {
        if (error) {
            *error = tr("只能移除用户安装的扩展。");
        }
        return false;
    }
    const QString directory = extension->directory;
    if (!pathInside(directory, m_userDirectory)) {
        if (error) {
            *error = tr("扩展目录越界，已拒绝删除。");
        }
        return false;
    }
    if (!QDir(directory).removeRecursively()) {
        if (error) {
            *error = tr("无法移除扩展目录：%1")
                         .arg(directory);
        }
        return false;
    }
    m_disabledIds.removeAll(id);
    saveEnabledState();
    return refresh(error);
}

bool Runtime::setEnabled(
    const QString& id,
    bool enabled,
    QString* error)
{
    const Extension* extension = find(id);
    if (!extension) {
        if (error) {
            *error = tr("未找到扩展：%1").arg(id);
        }
        return false;
    }
    m_disabledIds.removeAll(id);
    if (!enabled) {
        m_disabledIds.append(id);
    }
    if (!saveEnabledState(error)) {
        return false;
    }
    for (Extension& item : m_extensions) {
        if (item.id == id) {
            item.enabled = enabled;
            break;
        }
    }
    emit extensionsChanged();
    return true;
}

QUrl Runtime::entryUrl(const QString& id) const
{
    const Extension* extension = find(id);
    if (!extension) {
        return QUrl();
    }
    QUrl url;
    url.setScheme(QString::fromLatin1(kExtensionUrlScheme));
    url.setHost(extension->id);
    url.setPath(QStringLiteral("/") + extension->entry);
    return url;
}

QString Runtime::dataDirectoryFor(const QString& id) const
{
    return QDir(m_dataDirectory).filePath(id);
}

QString Runtime::userDirectory() const
{
    return m_userDirectory;
}

void Runtime::addBuiltInDirectory(const QString& directory)
{
    const QString normalized = normalizedDirectory(directory);
    if (!normalized.isEmpty()
        && !m_builtInDirectories.contains(normalized)) {
        m_builtInDirectories.append(normalized);
    }
}

QString Runtime::sourceLabel(Source source)
{
    return source == Source::User
        ? QObject::tr("用户安装")
        : QObject::tr("内置");
}

int Runtime::compareVersions(
    const QString& left,
    const QString& right)
{
    const QStringList leftParts =
        left.split(QLatin1Char('.'));
    const QStringList rightParts =
        right.split(QLatin1Char('.'));
    const int count =
        qMax(leftParts.size(), rightParts.size());
    for (int index = 0; index < count; ++index) {
        bool leftOk = false;
        bool rightOk = false;
        const int leftValue =
            index < leftParts.size()
            ? leftParts.at(index).toInt(&leftOk)
            : 0;
        const int rightValue =
            index < rightParts.size()
            ? rightParts.at(index).toInt(&rightOk)
            : 0;
        if (!leftOk || !rightOk) {
            return QString::localeAwareCompare(left, right);
        }
        if (leftValue < rightValue) {
            return -1;
        }
        if (leftValue > rightValue) {
            return 1;
        }
    }
    return 0;
}

bool Runtime::loadEnabledState(QString* error)
{
    m_disabledIds.clear();
    if (m_stateFile.isEmpty()
        || !QFileInfo::exists(m_stateFile)) {
        return true;
    }
    QFile file(m_stateFile);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        if (error) {
            *error = tr("扩展状态文件无效：%1")
                         .arg(parseError.errorString());
        }
        return false;
    }
    for (const QJsonValue& value :
         document.object()
             .value(QStringLiteral("disabled")).toArray()) {
        const QString id = value.toString().trimmed();
        if (!id.isEmpty() && !m_disabledIds.contains(id)) {
            m_disabledIds.append(id);
        }
    }
    return true;
}

bool Runtime::saveEnabledState(QString* error) const
{
    if (m_stateFile.isEmpty()) {
        return true;
    }
    if (!QDir().mkpath(QFileInfo(m_stateFile).absolutePath())) {
        if (error) {
            *error = tr("无法创建扩展状态目录。");
        }
        return false;
    }
    QJsonArray disabled;
    for (const QString& id : m_disabledIds) {
        disabled.append(id);
    }
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("disabled"), disabled);
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    file.write(
        QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}

bool Runtime::scanDirectory(
    const QString& directory,
    Source source,
    QHash<QString, Extension>* extensions,
    QString* error) const
{
    QDir root(directory);
    if (!root.exists()) {
        return true;
    }
    QStringList candidates;
    const QFileInfo rootManifest(
        root.filePath(
            QString::fromLatin1(kExtensionManifestFileName)));
    if (rootManifest.isFile()) {
        candidates.append(root.absolutePath());
    }
    const QFileInfoList children = root.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot,
        QDir::Name);
    for (const QFileInfo& child : children) {
        if (child.isSymLink()) {
            continue;
        }
        const QString manifest =
            QDir(child.absoluteFilePath()).filePath(
                QString::fromLatin1(kExtensionManifestFileName));
        if (QFileInfo(manifest).isFile()) {
            candidates.append(child.absoluteFilePath());
        }
    }
    for (const QString& candidate : candidates) {
        Extension extension;
        QString parseError;
        if (!readManifest(candidate, &extension, &parseError)) {
            if (error && !parseError.isEmpty()) {
                *error = parseError;
            }
            continue;
        }
        extension.source = source;
        extension.removable = source == Source::User;
        const auto existing = extensions->find(extension.id);
        if (existing == extensions->end()
            || sourcePriority(existing->source)
                <= sourcePriority(source)) {
            extensions->insert(extension.id, extension);
        }
    }
    return true;
}

bool Runtime::installBundle(
    const QByteArray& bundle,
    const QString& expectedId,
    bool allowUpdate,
    QString* error)
{
    if (bundle.isEmpty()
        || bundle.size() > kMaximumBundleBytes) {
        if (error) {
            *error = tr("扩展包为空或超过 48 MB。");
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(bundle, &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        if (error) {
            *error = tr("扩展包不是有效的 JSON：%1")
                         .arg(parseError.errorString());
        }
        return false;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt(-1)
            != kExtensionBundleSchemaVersion
        || !root.value(QStringLiteral("files")).isObject()) {
        if (error) {
            *error = tr("扩展包版本或 files 字段无效。");
        }
        return false;
    }
    const QJsonObject files =
        root.value(QStringLiteral("files")).toObject();
    if (files.isEmpty()
        || files.size() > kMaximumExtensionFiles) {
        if (error) {
            *error = tr("扩展包必须包含 1 至 500 个文件。");
        }
        return false;
    }

    QTemporaryDir staging;
    if (!staging.isValid()) {
        if (error) {
            *error = tr("无法创建扩展临时目录。");
        }
        return false;
    }
    qint64 totalBytes = 0;
    for (auto it = files.begin(); it != files.end(); ++it) {
        QString relative;
        if (!safeRelativePath(it.key(), &relative)) {
            if (error) {
                *error = tr("扩展包包含非法路径：%1")
                             .arg(it.key());
            }
            return false;
        }
        if (!it.value().isString()) {
            if (error) {
                *error = tr("扩展文件内容必须是 Base64：%1")
                             .arg(relative);
            }
            return false;
        }
        const QByteArray::FromBase64Result decoded =
            QByteArray::fromBase64Encoding(
                it.value().toString().toLatin1(),
                QByteArray::AbortOnBase64DecodingErrors);
        if (!decoded || decoded.decoded.isEmpty()) {
            if (error) {
                *error = tr("扩展文件包含无效 Base64：%1")
                             .arg(relative);
            }
            return false;
        }
        totalBytes += decoded.decoded.size();
        if (totalBytes > kMaximumDecodedBytes) {
            if (error) {
                *error = tr("扩展解压后超过 64 MB。");
            }
            return false;
        }
        const QString destination =
            QDir(staging.path()).filePath(relative);
        if (!QDir().mkpath(QFileInfo(destination).absolutePath())) {
            if (error) {
                *error = tr("无法创建扩展临时文件目录。");
            }
            return false;
        }
        QFile file(destination);
        if (!file.open(QIODevice::WriteOnly)) {
            if (error) {
                *error = file.errorString();
            }
            return false;
        }
        if (file.write(decoded.decoded) != decoded.decoded.size()) {
            if (error) {
                *error = tr("写入扩展临时文件失败。");
            }
            return false;
        }
    }
    return installDirectory(
        staging.path(), expectedId, allowUpdate, error);
}

bool Runtime::installDirectory(
    const QString& sourceDirectory,
    const QString& expectedId,
    bool allowUpdate,
    QString* error)
{
    const QFileInfo sourceInfo(sourceDirectory);
    if (!sourceInfo.isDir() || sourceInfo.isSymLink()) {
        if (error) {
            *error = tr("请选择有效的扩展目录，且不能是符号链接。");
        }
        return false;
    }
    Extension parsed;
    if (!readManifest(sourceDirectory, &parsed, error)) {
        return false;
    }
    if (!expectedId.isEmpty() && parsed.id != expectedId) {
        if (error) {
            *error = tr("扩展 ID 与市场条目不一致：%1")
                         .arg(parsed.id);
        }
        return false;
    }
    const Extension* existing = find(parsed.id);
    if (existing && existing->source == Source::BuiltIn) {
        if (error) {
            *error = tr("不能覆盖内置扩展：%1").arg(parsed.id);
        }
        return false;
    }
    if (existing && existing->source == Source::User && !allowUpdate) {
        if (error) {
            *error = tr("扩展已经安装：%1").arg(parsed.id);
        }
        return false;
    }
    if (!QDir().mkpath(m_userDirectory)) {
        if (error) {
            *error = tr("无法创建用户扩展目录：%1")
                         .arg(m_userDirectory);
        }
        return false;
    }

    const QString destination = normalizedDirectory(
        QDir(m_userDirectory).filePath(parsed.id));
    if (!pathInside(destination, m_userDirectory)
        || destination == normalizedDirectory(m_userDirectory)) {
        if (error) {
            *error = tr("扩展目标目录越界。");
        }
        return false;
    }
    const QString staging = normalizedDirectory(
        QDir(m_userDirectory).filePath(
            QStringLiteral(".install-%1")
                .arg(QUuid::createUuid().toString(
                    QUuid::WithoutBraces))));
    qint64 totalBytes = 0;
    int fileCount = 0;
    if (!copyDirectoryRecursive(
            sourceDirectory, staging,
            &totalBytes, &fileCount, error)) {
        QDir(staging).removeRecursively();
        return false;
    }
    Extension staged;
    if (!readManifest(staging, &staged, error)) {
        QDir(staging).removeRecursively();
        return false;
    }
    const QString backup = normalizedDirectory(
        QDir(m_userDirectory).filePath(
            QStringLiteral(".backup-%1-%2")
                .arg(
                    parsed.id,
                    QUuid::createUuid().toString(
                        QUuid::WithoutBraces))));
    const bool hadExisting = QFileInfo::exists(destination);
    if (hadExisting
        && (!pathInside(backup, m_userDirectory)
            || !QDir().rename(destination, backup))) {
        QDir(staging).removeRecursively();
        if (error) {
            *error = tr("无法备份旧扩展版本。");
        }
        return false;
    }
    if (!QDir().rename(staging, destination)) {
        if (hadExisting) {
            QDir().rename(backup, destination);
        }
        QDir(staging).removeRecursively();
        if (error) {
            *error = tr("无法安装扩展，已恢复旧版本。");
        }
        return false;
    }
    if (hadExisting) {
        QDir(backup).removeRecursively();
    }
    if (!refresh(error)) {
        return false;
    }
    return true;
}

bool Runtime::copyExtensionDirectory(
    const QString& sourceDirectory,
    const QString& destinationDirectory,
    QString* error) const
{
    qint64 totalBytes = 0;
    int fileCount = 0;
    return copyDirectoryRecursive(
        sourceDirectory, destinationDirectory,
        &totalBytes, &fileCount, error);
}

} // namespace Nebula::Extensions
