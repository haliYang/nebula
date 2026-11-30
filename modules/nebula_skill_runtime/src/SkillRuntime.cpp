#include <nebula/skills/SkillRuntime.h>

#include <QDir>
#include <QDirIterator>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace Nebula::Skills {
namespace {

constexpr qint64 kMaximumSkillBytes = 10 * 1024 * 1024;
constexpr int kMaximumSkillFiles = 500;
constexpr int kMaximumInstructions = 60000;
constexpr int kMaximumBundleBytes = 16 * 1024 * 1024;

bool isTextResource(const QString& path)
{
    static const QStringList extensions = {
        QStringLiteral("md"),
        QStringLiteral("markdown"),
        QStringLiteral("txt"),
        QStringLiteral("json"),
        QStringLiteral("yaml"),
        QStringLiteral("yml"),
        QStringLiteral("html"),
        QStringLiteral("htm"),
        QStringLiteral("css"),
        QStringLiteral("js"),
        QStringLiteral("ts"),
        QStringLiteral("py"),
        QStringLiteral("ps1"),
        QStringLiteral("sh"),
        QStringLiteral("sql"),
        QStringLiteral("puml"),
        QStringLiteral("plantuml"),
        QStringLiteral("mmd"),
        QStringLiteral("dot"),
        QStringLiteral("svg")
    };
    return extensions.contains(
        QFileInfo(path).suffix().toLower());
}

ResourceKind resourceKind(const QString& path)
{
    if (path.startsWith(QStringLiteral("references/"))) {
        return ResourceKind::Reference;
    }
    if (path.startsWith(QStringLiteral("assets/"))) {
        return ResourceKind::Asset;
    }
    if (path.startsWith(QStringLiteral("scripts/"))) {
        return ResourceKind::Script;
    }
    return ResourceKind::Other;
}

QString markdownTitle(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    const QStringList lines =
        QString::fromUtf8(file.read(8192))
            .split(QLatin1Char('\n'));
    for (QString line : lines) {
        line = line.trimmed();
        if (line.startsWith(QStringLiteral("# "))) {
            return line.mid(2).trimmed();
        }
    }
    return QString();
}

QString fileSha256(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
        hash.addData(file.read(64 * 1024));
    }
    return QString::fromLatin1(hash.result().toHex());
}

bool scanSkillResources(
    const QString& directory,
    const QJsonObject& manifest,
    Skill* skill,
    QString* error)
{
    struct Metadata {
        QString title;
        QString description;
    };
    QHash<QString, Metadata> metadata;
    const auto readMetadata = [&metadata](
                                  const QJsonArray& values) {
        for (const QJsonValue& value : values) {
            if (value.isString()) {
                QString path = value.toString().trimmed();
                path.replace(QLatin1Char('\\'), QLatin1Char('/'));
                if (!path.isEmpty()) {
                    metadata.insert(path, Metadata());
                }
                continue;
            }
            const QJsonObject object = value.toObject();
            QString path =
                object.value(QStringLiteral("path"))
                    .toString().trimmed();
            path.replace(QLatin1Char('\\'), QLatin1Char('/'));
            if (path.isEmpty()) {
                continue;
            }
            Metadata entry;
            entry.title =
                object.value(QStringLiteral("title"))
                    .toString().trimmed();
            entry.description =
                object.value(QStringLiteral("description"))
                    .toString().trimmed();
            metadata.insert(path, entry);
        }
    };
    readMetadata(
        manifest.value(QStringLiteral("resources")).toArray());
    readMetadata(
        manifest.value(QStringLiteral("references")).toArray());

    const QDir root(directory);
    QDirIterator iterator(
        directory,
        QDir::Files | QDir::NoDotAndDotDot,
        QDirIterator::Subdirectories);
    qint64 totalBytes = 0;
    int fileCount = 0;
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QString relative =
            QDir::fromNativeSeparators(
                root.relativeFilePath(path));
        if (relative == QStringLiteral("manifest.json")
            || relative == QStringLiteral("SKILL.md")) {
            continue;
        }
        const QFileInfo info(path);
        if (info.isSymLink()) {
            if (error) {
                *error = QObject::tr(
                    "Skill 资源不能是符号链接：%1").arg(relative);
            }
            return false;
        }
        ++fileCount;
        totalBytes += info.size();
        if (fileCount > kMaximumSkillFiles
            || totalBytes > kMaximumSkillBytes) {
            if (error) {
                *error = QObject::tr(
                    "Skill 资源超过 500 个文件或 10 MB 限制。");
            }
            return false;
        }
        SkillResource resource;
        resource.path = relative;
        resource.kind = resourceKind(relative);
        resource.text = isTextResource(relative);
        resource.size = info.size();
        resource.sha256 = fileSha256(path);
        const Metadata configured = metadata.value(relative);
        resource.title = configured.title;
        resource.description = configured.description;
        if (resource.title.isEmpty()
            && relative.endsWith(
                QStringLiteral(".md"), Qt::CaseInsensitive)) {
            resource.title = markdownTitle(path);
        }
        if (resource.title.isEmpty()) {
            resource.title = info.completeBaseName();
        }
        skill->resources.append(resource);
    }
    std::sort(
        skill->resources.begin(), skill->resources.end(),
        [](const SkillResource& left, const SkillResource& right) {
            return left.path < right.path;
        });
    return true;
}

QString normalizedDirectory(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    if (path.startsWith(QStringLiteral(":/"))) {
        return QDir::cleanPath(path);
    }
    return QDir::cleanPath(
        QDir::fromNativeSeparators(
            QFileInfo(path).absoluteFilePath()));
}

bool isDirectoryInside(
    const QString& candidate, const QString& parent)
{
    const QString childPath = normalizedDirectory(candidate);
    const QString parentPath = normalizedDirectory(parent);
    if (childPath.isEmpty() || parentPath.isEmpty()) {
        return false;
    }
#ifdef Q_OS_WIN
    constexpr Qt::CaseSensitivity sensitivity = Qt::CaseInsensitive;
#else
    constexpr Qt::CaseSensitivity sensitivity = Qt::CaseSensitive;
#endif
    if (QString::compare(childPath, parentPath, sensitivity) == 0) {
        return true;
    }
    return childPath.startsWith(
        parentPath + QLatin1Char('/'), sensitivity);
}

QString readTextFile(const QString& path, int maximumBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.read(maximumBytes));
}

bool parseSkill(
    const QString& directory,
    Source source,
    Skill* result,
    QString* error)
{
    const QFileInfo manifestInfo(
        QDir(directory).filePath(QStringLiteral("manifest.json")));
    const QFileInfo instructionsInfo(
        QDir(directory).filePath(QStringLiteral("SKILL.md")));
    if (!manifestInfo.isFile() || !instructionsInfo.isFile()) {
        if (error) {
            *error = QObject::tr(
                "Skill 目录必须包含 manifest.json 和 SKILL.md：%1")
                         .arg(directory);
        }
        return false;
    }

    QFile manifestFile(manifestInfo.absoluteFilePath());
    if (!manifestFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) {
            *error = manifestFile.errorString();
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument manifest =
        QJsonDocument::fromJson(manifestFile.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !manifest.isObject()) {
        if (error) {
            *error = QObject::tr("Skill 清单无效：%1")
                         .arg(parseError.errorString());
        }
        return false;
    }
    const QJsonObject root = manifest.object();
    Skill skill;
    skill.id = root.value(QStringLiteral("id")).toString().trimmed();
    skill.name = root.value(QStringLiteral("name")).toString().trimmed();
    skill.version =
        root.value(QStringLiteral("version")).toString().trimmed();
    skill.description =
        root.value(QStringLiteral("description")).toString().trimmed();
    const QJsonObject publisher =
        root.value(QStringLiteral("publisher")).toObject();
    skill.publisher =
        publisher.value(QStringLiteral("name"))
            .toString(skill.id).trimmed();
    skill.minimumEditorVersion =
        root.value(QStringLiteral("minEditorVersion"))
            .toString().trimmed();
    skill.directory = normalizedDirectory(directory);
    skill.source = source;
    skill.removable = source == Source::User;
    skill.instructions =
        readTextFile(instructionsInfo.absoluteFilePath(), kMaximumInstructions);

    static const QRegularExpression validId(
        QStringLiteral("^[a-z0-9][a-z0-9._-]{1,79}$"));
    if (!validId.match(skill.id).hasMatch()) {
        if (error) {
            *error = QObject::tr(
                "Skill id 只能包含小写字母、数字、点、下划线和连字符：%1")
                         .arg(skill.id);
        }
        return false;
    }
    if (skill.name.isEmpty() || skill.version.isEmpty()
        || skill.instructions.trimmed().isEmpty()) {
        if (error) {
            *error = QObject::tr(
                "Skill 的 name、version 和 SKILL.md 内容不能为空：%1")
                         .arg(skill.id);
        }
        return false;
    }
    for (const QJsonValue& permission :
         root.value(QStringLiteral("permissions")).toArray()) {
        const QString value = permission.toString().trimmed();
        if (!value.isEmpty() && !skill.permissions.contains(value)) {
            skill.permissions.append(value);
        }
    }
    const QJsonArray editorActions =
        root.value(QStringLiteral("editor")).toObject()
            .value(QStringLiteral("actions")).toArray();
    for (const QJsonValue& value : editorActions) {
        const QJsonObject object = value.toObject();
        EditorAction action;
        action.id =
            object.value(QStringLiteral("id")).toString().trimmed();
        action.label =
            object.value(QStringLiteral("label")).toString().trimmed();
        action.output =
            object.value(QStringLiteral("output")).toString().trimmed();
        action.write =
            object.value(QStringLiteral("write")).toBool(
                action.output.startsWith(QStringLiteral("replace")));
        for (const QJsonValue& scope :
             object.value(QStringLiteral("scopes")).toArray()) {
            const QString name = scope.toString().trimmed();
            if ((name == QStringLiteral("selection")
                 || name == QStringLiteral("document"))
                && !action.scopes.contains(name)) {
                action.scopes.append(name);
            }
        }
        if (action.id.isEmpty() || action.label.isEmpty()
            || action.output.isEmpty() || action.scopes.isEmpty()) {
            continue;
        }
        const bool duplicate = std::any_of(
            skill.editorActions.cbegin(),
            skill.editorActions.cend(),
            [&action](const EditorAction& existing) {
                return existing.id == action.id;
            });
        if (!duplicate) {
            skill.editorActions.append(action);
        }
    }
    if (!scanSkillResources(directory, root, &skill, error)) {
        return false;
    }
    *result = skill;
    return true;
}

int sourcePriority(Source source)
{
    switch (source) {
    case Source::BuiltIn:
        return 0;
    case Source::User:
        return 1;
    case Source::Workspace:
        return 2;
    }
    return 0;
}

} // namespace

Runtime::Runtime(
    QString builtInDirectory,
    QString userDirectory,
    QString stateFile,
    QObject* parent)
    : QObject(parent)
    , m_builtInDirectory(
          normalizedDirectory(builtInDirectory))
    , m_userDirectory(normalizedDirectory(userDirectory))
    , m_stateFile(std::move(stateFile))
{
    loadEnabledState();
}

const QVector<Skill>& Runtime::skills() const
{
    return m_skills;
}

const Skill* Runtime::find(const QString& id) const
{
    for (const Skill& skill : m_skills) {
        if (skill.id == id) {
            return &skill;
        }
    }
    return nullptr;
}

bool Runtime::refresh(
    const QStringList& workspaceSkillDirectories,
    QString* error)
{
    m_workspaceDirectories.clear();
    for (const QString& directory :
         workspaceSkillDirectories) {
        const QString normalized = normalizedDirectory(directory);
        if (!normalized.isEmpty()
            && !m_workspaceDirectories.contains(normalized)) {
            m_workspaceDirectories.append(normalized);
        }
    }

    QHash<QString, Skill> byId;
    QStringList errors;
    scanDirectory(
        m_builtInDirectory, Source::BuiltIn, &byId, error);
    scanDirectory(
        m_userDirectory, Source::User, &byId, error);
    for (const QString& directory : m_workspaceDirectories) {
        scanDirectory(
            directory, Source::Workspace, &byId, error);
    }

    QVector<Skill> skills;
    skills.reserve(byId.size());
    for (auto it = byId.cbegin(); it != byId.cend(); ++it) {
        Skill skill = it.value();
        skill.enabled = m_enabledIds.contains(skill.id);
        skills.append(skill);
    }
    std::sort(
        skills.begin(), skills.end(),
        [](const Skill& left, const Skill& right) {
            if (left.source != right.source) {
                return sourcePriority(left.source)
                    > sourcePriority(right.source);
            }
            return QString::localeAwareCompare(
                       left.name, right.name) < 0;
        });
    m_skills = std::move(skills);
    emit skillsChanged();
    return true;
}

bool Runtime::installFromDirectory(
    const QString& sourceDirectory,
    QString* error)
{
    const QFileInfo sourceInfo(sourceDirectory);
    if (!sourceInfo.isDir() || sourceInfo.isSymLink()) {
        if (error) {
            *error = tr("请选择有效的 Skill 目录，且该目录不能是符号链接。");
        }
        return false;
    }
    Skill parsed;
    if (!parseSkill(sourceDirectory, Source::User, &parsed, error)) {
        return false;
    }
    if (parsed.id.isEmpty()) {
        return false;
    }
    const QDir userRoot(m_userDirectory);
    if (!QDir().mkpath(m_userDirectory)) {
        if (error) {
            *error = tr("无法创建 Skill 目录：%1")
                         .arg(m_userDirectory);
        }
        return false;
    }
    const QString destination = normalizedDirectory(
        userRoot.filePath(parsed.id));
    if (QFileInfo::exists(destination)) {
        if (error) {
            *error = tr("Skill 已安装：%1").arg(parsed.id);
        }
        return false;
    }
    if (!isDirectoryInside(destination, m_userDirectory)
        || !copySkillDirectory(
            sourceDirectory, destination, error)) {
        return false;
    }
    return refresh(m_workspaceDirectories, error);
}

bool Runtime::installFromBundle(
    const QByteArray& bundle,
    const QString& expectedId,
    QString* error)
{
    return installBundle(bundle, expectedId, false, error);
}

bool Runtime::updateFromBundle(
    const QByteArray& bundle,
    const QString& expectedId,
    QString* error)
{
    if (expectedId.isEmpty()) {
        if (error) {
            *error = tr("更新 Skill 时必须提供预期 ID。");
        }
        return false;
    }
    return installBundle(bundle, expectedId, true, error);
}

QVector<SkillResource> Runtime::resources(
    const QString& skillId) const
{
    const Skill* skill = find(skillId);
    return skill ? skill->resources : QVector<SkillResource>();
}

QString Runtime::readResource(
    const QString& skillId,
    const QString& relativePath,
    int maximumBytes,
    QString* error) const
{
    const Skill* skill = find(skillId);
    if (!skill) {
        if (error) {
            *error = tr("未找到 Skill：%1").arg(skillId);
        }
        return QString();
    }
    QString path = QDir::fromNativeSeparators(
        QDir::cleanPath(relativePath.trimmed()));
    if (path.startsWith(QStringLiteral("./"))) {
        path.remove(0, 2);
    }
    if (path.isEmpty() || QDir::isAbsolutePath(path)
        || path.startsWith(QStringLiteral("../"))
        || path.contains(QStringLiteral("/../"))
        || path.contains(QLatin1Char(':'))) {
        if (error) {
            *error = tr("Skill 资源路径无效。");
        }
        return QString();
    }
    const auto it = std::find_if(
        skill->resources.cbegin(), skill->resources.cend(),
        [&path](const SkillResource& resource) {
            return resource.path == path;
        });
    if (it == skill->resources.cend()) {
        if (error) {
            *error = tr("Skill 中不存在该资源：%1").arg(path);
        }
        return QString();
    }
    if (!it->text) {
        if (error) {
            *error = tr("该资源不是可读取的文本文件：%1").arg(path);
        }
        return QString();
    }
    const int limit = qBound(1, maximumBytes, 512 * 1024);
    if (it->size > limit) {
        if (error) {
            *error = tr("Skill 资源超过单次读取限制：%1").arg(path);
        }
        return QString();
    }
    const QString absolute =
        QDir(skill->directory).filePath(path);
    if (!isDirectoryInside(absolute, skill->directory)) {
        if (error) {
            *error = tr("Skill 资源路径越界。");
        }
        return QString();
    }
    QFile file(absolute);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        return QString();
    }
    return QString::fromUtf8(file.read(limit));
}

QString Runtime::instructionsWithReferences(
    const QString& skillId,
    int maximumCharacters) const
{
    const Skill* skill = find(skillId);
    if (!skill) {
        return QString();
    }
    const int limit = qMax(0, maximumCharacters);
    QString result = skill->instructions.trimmed();
    for (const SkillResource& resource : skill->resources) {
        if (resource.kind != ResourceKind::Reference
            || !resource.text) {
            continue;
        }
        if (result.size() >= limit) {
            break;
        }
        const int remaining = limit - result.size();
        if (remaining < 512) {
            break;
        }
        QString error;
        const QString content = readResource(
            skillId, resource.path,
            qMin(remaining - 256, 12000), &error);
        if (!content.isEmpty()) {
            result += QStringLiteral(
                "\n\n## Reference: %1\n\n%2")
                .arg(resource.path, content.trimmed());
        }
    }
    return result.left(limit);
}

bool Runtime::installBundle(
    const QByteArray& bundle,
    const QString& expectedId,
    bool allowUpdate,
    QString* error)
{
    if (bundle.isEmpty() || bundle.size() > kMaximumBundleBytes) {
        if (error) {
            *error = tr("Skill 包为空或超过 16 MB 下载限制。");
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(bundle, &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        if (error) {
            *error = tr("Skill 包不是有效的 JSON：%1")
                         .arg(parseError.errorString());
        }
        return false;
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("schemaVersion")).toInt(-1) != 1
        || !root.value(QStringLiteral("files")).isObject()) {
        if (error) {
            *error = tr("Skill 包版本或 files 字段无效。");
        }
        return false;
    }
    const QJsonObject files =
        root.value(QStringLiteral("files")).toObject();
    if (files.isEmpty() || files.size() > kMaximumSkillFiles) {
        if (error) {
            *error = tr("Skill 包必须包含 1 至 500 个文件。");
        }
        return false;
    }

    QTemporaryDir staging;
    if (!staging.isValid()) {
        if (error) {
            *error = tr("无法创建 Skill 临时目录。");
        }
        return false;
    }
    qint64 totalBytes = 0;
    for (auto it = files.begin(); it != files.end(); ++it) {
        QString relative = it.key().trimmed();
        relative.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (relative.isEmpty() || QDir::isAbsolutePath(relative)
            || relative.contains(QLatin1Char(':'))
            || relative.startsWith(QStringLiteral("../"))
            || relative.contains(QStringLiteral("/../"))
            || relative.endsWith(QStringLiteral("/.."))) {
            if (error) {
                *error = tr("Skill 包包含非法路径：%1").arg(it.key());
            }
            return false;
        }
        if (!it.value().isString()) {
            if (error) {
                *error = tr("Skill 包文件内容必须是 Base64 字符串：%1")
                             .arg(relative);
            }
            return false;
        }
        const QByteArray::FromBase64Result decoded =
            QByteArray::fromBase64Encoding(
                it.value().toString().toLatin1(),
                QByteArray::AbortOnBase64DecodingErrors);
        if (!decoded) {
            if (error) {
                *error = tr("Skill 包包含无效 Base64：%1")
                             .arg(relative);
            }
            return false;
        }
        const QByteArray content = decoded.decoded;
        totalBytes += content.size();
        if (totalBytes > kMaximumSkillBytes) {
            if (error) {
                *error = tr("Skill 包解压后超过 10 MB 限制。");
            }
            return false;
        }
        const QString destination =
            QDir(staging.path()).filePath(relative);
        if (!isDirectoryInside(
                QFileInfo(destination).absolutePath(),
                staging.path())) {
            if (error) {
                *error = tr("Skill 包包含越界路径。");
            }
            return false;
        }
        if (!QDir().mkpath(
                QFileInfo(destination).absolutePath())) {
            if (error) {
                *error = tr("无法创建 Skill 包子目录。");
            }
            return false;
        }
        QSaveFile file(destination);
        if (!file.open(QIODevice::WriteOnly)
            || file.write(content) != content.size()
            || !file.commit()) {
            if (error) {
                *error = tr("无法写入 Skill 包文件：%1")
                             .arg(relative);
            }
            return false;
        }
    }

    Skill parsed;
    if (!parseSkill(staging.path(), Source::User, &parsed, error)) {
        return false;
    }
    if (!expectedId.isEmpty() && parsed.id != expectedId) {
        if (error) {
            *error = tr("Skill 包 ID“%1”与市场条目“%2”不匹配。")
                         .arg(parsed.id, expectedId);
        }
        return false;
    }
    if (!allowUpdate) {
        return installFromDirectory(staging.path(), error);
    }
    const QDir userRoot(m_userDirectory);
    if (!QDir().mkpath(m_userDirectory)) {
        if (error) {
            *error = tr("无法创建 Skill 目录：%1")
                         .arg(m_userDirectory);
        }
        return false;
    }
    const QString destination =
        normalizedDirectory(userRoot.filePath(parsed.id));
    if (!isDirectoryInside(destination, m_userDirectory)
        || destination == normalizedDirectory(m_userDirectory)) {
        if (error) {
            *error = tr("Skill 更新路径不在用户目录中。");
        }
        return false;
    }
    if (!QFileInfo::exists(destination)) {
        return installFromDirectory(staging.path(), error);
    }
    const QFileInfo destinationInfo(destination);
    if (!destinationInfo.isDir() || destinationInfo.isSymLink()) {
        if (error) {
            *error = tr("现有 Skill 目录无效或为符号链接。");
        }
        return false;
    }
    Skill existing;
    if (!parseSkill(
            destination, Source::User, &existing, error)) {
        return false;
    }
    if (existing.id != parsed.id) {
        if (error) {
            *error = tr("现有 Skill ID 与更新包不一致。");
        }
        return false;
    }
    if (compareVersions(parsed.version, existing.version) <= 0) {
        if (error) {
            *error = tr("更新版本 %1 不高于已安装版本 %2。")
                         .arg(parsed.version, existing.version);
        }
        return false;
    }

    const QString backup = normalizedDirectory(
        userRoot.filePath(
            QStringLiteral(".backup-%1-%2")
                .arg(
                    parsed.id,
                    QUuid::createUuid().toString(
                        QUuid::WithoutBraces))));
    if (!isDirectoryInside(backup, m_userDirectory)
        || !QDir().rename(destination, backup)) {
        if (error) {
            *error = tr("无法备份现有 Skill 以执行更新。");
        }
        return false;
    }
    if (!copySkillDirectory(
            staging.path(), destination, error)) {
        QDir(destination).removeRecursively();
        if (!QDir().rename(backup, destination) && error) {
            *error += tr("\n旧版本备份保留在：%1").arg(backup);
        }
        return false;
    }
    if (!QDir(backup).removeRecursively()) {
        if (error) {
            *error = tr("Skill 已更新，但无法清理旧版本备份：%1")
                         .arg(backup);
        }
    }
    return refresh(m_workspaceDirectories, error);
}

bool Runtime::removeSkill(
    const QString& id, QString* error)
{
    const Skill* skill = find(id);
    if (!skill || !skill->removable
        || skill->source != Source::User) {
        if (error) {
            *error = tr("只能移除用户安装的 Skill。");
        }
        return false;
    }
    const QString directory = skill->directory;
    if (!isDirectoryInside(directory, m_userDirectory)
        || directory == normalizedDirectory(m_userDirectory)) {
        if (error) {
            *error = tr("Skill 路径不在用户 Skill 目录中。");
        }
        return false;
    }
    QDir target(directory);
    if (!target.removeRecursively()) {
        if (error) {
            *error = tr("无法移除 Skill：%1").arg(id);
        }
        return false;
    }
    m_enabledIds.removeAll(id);
    saveEnabledState();
    return refresh(m_workspaceDirectories, error);
}

bool Runtime::setEnabled(
    const QString& id, bool enabled,
    QString* error)
{
    const Skill* skill = find(id);
    if (!skill) {
        if (error) {
            *error = tr("未找到 Skill：%1").arg(id);
        }
        return false;
    }
    if (enabled && !m_enabledIds.contains(id)) {
        m_enabledIds.append(id);
    } else if (!enabled) {
        m_enabledIds.removeAll(id);
    }
    if (!saveEnabledState(error)) {
        return false;
    }
    for (Skill& item : m_skills) {
        if (item.id == id) {
            item.enabled = enabled;
        }
    }
    emit skillsChanged();
    return true;
}

QVector<Skill> Runtime::enabledSkills() const
{
    QVector<Skill> result;
    for (const Skill& skill : m_skills) {
        if (skill.enabled) {
            result.append(skill);
        }
    }
    return result;
}

QString Runtime::contextForEnabledSkills(
    int maximumCharacters) const
{
    QString result;
    for (const Skill& skill : m_skills) {
        if (!skill.enabled) {
            continue;
        }
        const QString section =
            QStringLiteral(
                "\n\n## Active Skill: %1 (%2)\n\n%3")
                .arg(skill.name, skill.version,
                     skill.instructions.trimmed());
        if (result.size() + section.size()
            > qMax(0, maximumCharacters)) {
            break;
        }
        result += section;
    }
    return result.trimmed();
}

QString Runtime::resourceCatalogForEnabledSkills(
    int maximumCharacters) const
{
    QString result;
    for (const Skill& skill : m_skills) {
        if (!skill.enabled) {
            continue;
        }
        for (const SkillResource& resource : skill.resources) {
            if (resource.kind != ResourceKind::Reference
                || !resource.text) {
                continue;
            }
            const QString line =
                QStringLiteral("- %1 :: %2 — %3\n")
                    .arg(
                        skill.id,
                        resource.path,
                        resource.description.isEmpty()
                            ? resource.title
                            : resource.description);
            if (result.size() + line.size()
                > qMax(0, maximumCharacters)) {
                return result.trimmed();
            }
            result += line;
        }
    }
    return result.trimmed();
}

QString Runtime::userDirectory() const
{
    return m_userDirectory;
}

QString Runtime::sourceLabel(Source source)
{
    switch (source) {
    case Source::Workspace:
        return tr("工作区");
    case Source::User:
        return tr("用户安装");
    case Source::BuiltIn:
        return tr("内置");
    }
    return tr("未知");
}

int Runtime::compareVersions(
    const QString& left, const QString& right)
{
    const auto compareParts = [](const QString& a, const QString& b) {
        const QStringList leftParts = a.split(
            QRegularExpression(QStringLiteral("[._-]")),
            Qt::SkipEmptyParts);
        const QStringList rightParts = b.split(
            QRegularExpression(QStringLiteral("[._-]")),
            Qt::SkipEmptyParts);
        const int count = qMax(leftParts.size(), rightParts.size());
        for (int index = 0; index < count; ++index) {
            if (index >= leftParts.size()) {
                return -1;
            }
            if (index >= rightParts.size()) {
                return 1;
            }
            bool leftNumeric = false;
            bool rightNumeric = false;
            const qlonglong leftNumber =
                leftParts.at(index).toLongLong(&leftNumeric);
            const qlonglong rightNumber =
                rightParts.at(index).toLongLong(&rightNumeric);
            if (leftNumeric && rightNumeric) {
                if (leftNumber != rightNumber) {
                    return leftNumber < rightNumber ? -1 : 1;
                }
                continue;
            }
            const int compared = QString::localeAwareCompare(
                leftParts.at(index), rightParts.at(index));
            if (compared != 0) {
                return compared < 0 ? -1 : 1;
            }
        }
        return 0;
    };

    const QString leftCore = left.section(QLatin1Char('-'), 0, 0);
    const QString rightCore = right.section(QLatin1Char('-'), 0, 0);
    const int coreComparison = compareParts(leftCore, rightCore);
    if (coreComparison != 0) {
        return coreComparison;
    }
    const QString leftPreview =
        left.section(QLatin1Char('-'), 1);
    const QString rightPreview =
        right.section(QLatin1Char('-'), 1);
    if (leftPreview.isEmpty() && rightPreview.isEmpty()) {
        return 0;
    }
    if (leftPreview.isEmpty()) {
        return 1;
    }
    if (rightPreview.isEmpty()) {
        return -1;
    }
    return compareParts(leftPreview, rightPreview);
}

bool Runtime::loadEnabledState(QString* error)
{
    m_enabledIds.clear();
    QFile file(m_stateFile);
    if (!file.exists()) {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll());
    for (const QJsonValue& id :
         document.object()
             .value(QStringLiteral("enabled"))
             .toArray()) {
        const QString value = id.toString().trimmed();
        if (!value.isEmpty() && !m_enabledIds.contains(value)) {
            m_enabledIds.append(value);
        }
    }
    return true;
}

bool Runtime::saveEnabledState(QString* error) const
{
    QDir().mkpath(QFileInfo(m_stateFile).absolutePath());
    QJsonArray enabled;
    for (const QString& id : m_enabledIds) {
        enabled.append(id);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("enabled"), enabled);
    QSaveFile file(m_stateFile);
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

bool Runtime::scanDirectory(
    const QString& directory,
    Source source,
    QHash<QString, Skill>* skills,
    QString* error) const
{
    if (!skills || directory.isEmpty()) {
        return false;
    }
    const QDir root(directory);
    if (!root.exists()) {
        return true;
    }
    const QFileInfoList entries = root.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    bool found = false;
    for (const QFileInfo& entry : entries) {
        if (entry.isSymLink()) {
            if (error && error->isEmpty()) {
                *error = tr("Skill 目录不能是符号链接：%1")
                             .arg(entry.absoluteFilePath());
            }
            continue;
        }
        Skill skill;
        QString skillError;
        if (!parseSkill(
                entry.absoluteFilePath(), source,
                &skill, &skillError)) {
            if (error && error->isEmpty()) {
                *error = skillError;
            }
            continue;
        }
        found = true;
        const auto existing = skills->constFind(skill.id);
        if (existing == skills->cend()
            || sourcePriority(skill.source)
                >= sourcePriority(existing.value().source)) {
            skills->insert(skill.id, skill);
        }
    }
    return found;
}

bool Runtime::copySkillDirectory(
    const QString& sourceDirectory,
    const QString& destinationDirectory,
    QString* error) const
{
    if (!QDir().mkpath(destinationDirectory)) {
        if (error) {
            *error = tr("无法创建 Skill 安装目录。");
        }
        return false;
    }
    QDirIterator iterator(
        sourceDirectory,
        QDir::Files | QDir::NoDotAndDotDot,
        QDirIterator::Subdirectories);
    qint64 totalBytes = 0;
    int fileCount = 0;
    while (iterator.hasNext()) {
        const QString sourcePath = iterator.next();
        const QFileInfo sourceInfo(sourcePath);
        if (sourceInfo.isSymLink()) {
            if (error) {
                *error = tr("Skill 包不能包含符号链接。");
            }
            return false;
        }
        totalBytes += sourceInfo.size();
        ++fileCount;
        if (totalBytes > kMaximumSkillBytes
            || fileCount > kMaximumSkillFiles) {
            if (error) {
                *error = tr("Skill 包超过 10 MB 或 500 个文件限制。");
            }
            return false;
        }
        const QString relative =
            QDir(sourceDirectory).relativeFilePath(sourcePath);
        if (relative.startsWith(QStringLiteral("../"))
            || QDir::isAbsolutePath(relative)) {
            if (error) {
                *error = tr("Skill 包含非法路径。");
            }
            return false;
        }
        const QString destinationPath =
            QDir(destinationDirectory).filePath(relative);
        if (!isDirectoryInside(
                QFileInfo(destinationPath).absolutePath(),
                destinationDirectory)) {
            if (error) {
                *error = tr("Skill 包含越界路径。");
            }
            return false;
        }
        QDir().mkpath(QFileInfo(destinationPath).absolutePath());
        if (!QFile::copy(sourcePath, destinationPath)) {
            if (error) {
                *error = tr("无法复制 Skill 文件：%1").arg(relative);
            }
            return false;
        }
    }
    Skill validation;
    return parseSkill(
        destinationDirectory, Source::User, &validation, error);
}

} // namespace Nebula::Skills
