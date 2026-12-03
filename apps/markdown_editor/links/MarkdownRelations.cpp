#include "MarkdownRelations.h"

#include <nebula/relationship_graph/RelationshipGraph.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <memory>

namespace {
constexpr qint64 kMaximumReadBytes = 4 * 1024 * 1024;

struct ParsedLink
{
    QString target;
    QString label;
    QString fragment;
    int line = 1;
    bool wikiLink = false;
};

struct FileRecord
{
    QString path;
    QString key;
    QString sourceDirectory;
    QString title;
    QStringList aliases;
    QVector<ParsedLink> links;
    qint64 size = -1;
    qint64 modified = -1;
    uint contentHash = 0;
};

struct IndexedFile
{
    QString path;
    QString rootPath;
    qint64 size = 0;
    qint64 modified = 0;
};

QString normalizedPath(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return QDir::cleanPath(
        QDir::fromNativeSeparators(
            canonical.isEmpty()
                ? info.absoluteFilePath() : canonical));
}

QString lexicalPath(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    return QDir::cleanPath(
        QDir::fromNativeSeparators(
            QFileInfo(path).absoluteFilePath()));
}

QString pathKeyFromNormalized(const QString& normalized)
{
#ifdef Q_OS_WIN
    return normalized.toLower();
#else
    return normalized;
#endif
}

QString pathKey(const QString& path)
{
    return pathKeyFromNormalized(lexicalPath(path));
}

QString aliasKey(const QString& value)
{
    QString result =
        QDir::fromNativeSeparators(value).trimmed();
    while (result.startsWith(QLatin1Char('/'))) {
        result.remove(0, 1);
    }
    const int dot = result.lastIndexOf(QLatin1Char('.'));
    const QString suffix =
        QFileInfo(result).suffix().toLower();
    if (dot > 0
        && (suffix == QStringLiteral("md")
            || suffix == QStringLiteral("markdown")
            || suffix == QStringLiteral("mdown"))) {
        result.truncate(dot);
    }
#ifdef Q_OS_WIN
    return result.toLower();
#else
    return result;
#endif
}

QString decodedLinkTarget(QString target)
{
    target = target.trimmed();
    if (target.startsWith(QLatin1Char('<'))
        && target.endsWith(QLatin1Char('>'))) {
        target = target.mid(1, target.size() - 2);
    }
    target = target.section(QLatin1Char('#'), 0, 0);
    target = target.section(QLatin1Char('?'), 0, 0);
    return QUrl::fromPercentEncoding(
        target.toUtf8()).trimmed();
}

QString markdownLinkFragment(const QString& target)
{
    QString value = target.trimmed();
    if (value.startsWith(QLatin1Char('<'))
        && value.endsWith(QLatin1Char('>'))) {
        value = value.mid(1, value.size() - 2).trimmed();
    }
    const QUrl url(value);
    const QString scheme = url.scheme().toLower();
    if (!scheme.isEmpty()
        && scheme != QStringLiteral("file")) {
        return QString();
    }
    if (scheme == QStringLiteral("file")) {
        return url.fragment();
    }
    const int heading =
        value.indexOf(QLatin1Char('#'));
    return heading >= 0
        ? value.mid(heading + 1).trimmed()
        : QString();
}

bool isExternalTarget(const QString& target)
{
    const QString lower = target.toLower();
    return lower.startsWith(QStringLiteral("http:"))
        || lower.startsWith(QStringLiteral("https:"))
        || lower.startsWith(QStringLiteral("mailto:"))
        || lower.startsWith(QStringLiteral("data:"))
        || lower.startsWith(QStringLiteral("qrc:"))
        || lower.startsWith(QStringLiteral("file:"));
}

bool isMarkdownPath(const QString& path)
{
    const QString suffix =
        QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("md")
        || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown");
}

QString resolvePathTarget(
    const QString& sourcePath,
    const QString& target,
    const QHash<QString, QString>& byPath)
{
    const QString cleanTarget =
        decodedLinkTarget(target);
    if (cleanTarget.isEmpty()
        || isExternalTarget(cleanTarget)) {
        return QString();
    }
    const QFileInfo targetInfo(cleanTarget);
    if (targetInfo.isAbsolute()) {
        return byPath.value(pathKey(cleanTarget));
    }
    const QDir sourceDirectory =
        sourcePath.isEmpty()
        ? QDir::current()
        : QFileInfo(sourcePath).absoluteDir();
    const QString candidate = QDir::cleanPath(
        sourceDirectory.absoluteFilePath(cleanTarget));
    if (const QString known = byPath.value(pathKey(candidate));
        !known.isEmpty()) {
        return known;
    }
    if (targetInfo.suffix().isEmpty()) {
        for (const QString& suffix :
             {QStringLiteral(".md"),
              QStringLiteral(".markdown"),
              QStringLiteral(".mdown")}) {
            const QString known =
                byPath.value(pathKey(candidate + suffix));
            if (!known.isEmpty()) {
                return known;
            }
        }
    }
    return QString();
}

QString resolveWikiTarget(
    const QString& sourcePath,
    const QString& target,
    const QHash<QString, QString>& byAlias,
    const QHash<QString, QString>& byPath)
{
    QString cleanTarget = decodedLinkTarget(target);
    if (cleanTarget.isEmpty()) {
        return QString();
    }
    if (cleanTarget.contains(QLatin1Char('/'))
        || cleanTarget.contains(QLatin1Char('\\'))) {
        const QString pathMatch = resolvePathTarget(
            sourcePath, cleanTarget, byPath);
        if (!pathMatch.isEmpty()) {
            return pathMatch;
        }
    }
    const QString exactAlias =
        byAlias.value(aliasKey(cleanTarget));
    if (!exactAlias.isEmpty()) {
        return exactAlias;
    }
    cleanTarget.replace(
        QLatin1Char('\\'), QLatin1Char('/'));
    const int slash =
        cleanTarget.lastIndexOf(QLatin1Char('/'));
    return slash >= 0
        ? byAlias.value(
              aliasKey(cleanTarget.mid(slash + 1)))
        : QString();
}

QString readDocument(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(
        file.read(kMaximumReadBytes));
}

QString documentTitle(
    const QString& path, const QString& content)
{
    static const QRegularExpression heading(
        QStringLiteral(
            "^\\s{0,3}#{1,6}\\s+(.+?)\\s*#*\\s*$"),
        QRegularExpression::MultilineOption);
    const QRegularExpressionMatch match =
        heading.match(content);
    return match.hasMatch()
        ? match.captured(1).trimmed()
        : QFileInfo(path).completeBaseName();
}

QVector<int> newlinePositions(const QString& content)
{
    QVector<int> positions;
    int position = -1;
    while ((position =
                content.indexOf(
                    QLatin1Char('\n'), position + 1)) >= 0) {
        positions.append(position);
    }
    return positions;
}

int lineNumberAt(
    const QVector<int>& newlines, int position)
{
    return static_cast<int>(
               std::lower_bound(
                   newlines.cbegin(), newlines.cend(), position)
               - newlines.cbegin())
        + 1;
}

QString relativeAlias(
    const QString& rootPath, const QString& filePath)
{
    return QDir::cleanPath(
        QDir(rootPath).relativeFilePath(filePath));
}

QStringList recordAliases(
    const QString& path,
    const QString& rootPath,
    const QString& title)
{
    QStringList aliases{
        title,
        QFileInfo(path).completeBaseName(),
        QFileInfo(path).fileName()
    };
    if (!rootPath.isEmpty()) {
        aliases.append(relativeAlias(rootPath, path));
    }
    aliases.removeDuplicates();
    return aliases;
}

FileRecord parseFileRecord(
    const QString& path,
    const QString& rootPath,
    const QString& content,
    const QString& titleOverride = QString(),
    qint64 size = -1,
    qint64 modified = -1)
{
    FileRecord record;
    record.path = path;
    record.key = pathKey(path);
    record.sourceDirectory =
        path.isEmpty()
        ? QDir::currentPath()
        : QFileInfo(path).absolutePath();
    record.title = titleOverride.trimmed();
    if (record.title.isEmpty()) {
        record.title = path.isEmpty()
            ? QStringLiteral("未命名")
            : documentTitle(path, content);
    }
    record.aliases =
        recordAliases(path, rootPath, record.title);
    record.size = size;
    record.modified = modified;
    record.contentHash = qHash(content);

    const QVector<int> newlines =
        newlinePositions(content);
    const auto wikiLinks =
        Nebula::RelationshipGraph::WikiLink::parse(content);
    for (const auto& reference : wikiLinks) {
        ParsedLink link;
        link.target = reference.target;
        link.label = reference.label;
        link.fragment = reference.fragment;
        link.line =
            lineNumberAt(newlines, reference.start);
        link.wikiLink = true;
        record.links.append(link);
    }
    const auto markdownLinks =
        Nebula::RelationshipGraph::MarkdownLink::parse(content);
    for (const auto& reference : markdownLinks) {
        ParsedLink link;
        link.target = reference.target;
        link.label = reference.label;
        link.fragment =
            markdownLinkFragment(reference.target);
        link.line =
            lineNumberAt(newlines, reference.start);
        record.links.append(link);
    }
    return record;
}

QString rootPathForFile(
    const QString& path, const QStringList& rootPaths)
{
    const QString key = pathKey(path);
    QString best;
    for (const QString& root : rootPaths) {
        const QString cleanRoot =
            lexicalPath(root);
        const QString rootPrefix =
            pathKeyFromNormalized(cleanRoot)
            + QLatin1Char('/');
        if ((key == pathKeyFromNormalized(cleanRoot)
             || key.startsWith(rootPrefix))
            && cleanRoot.size() > best.size()) {
            best = cleanRoot;
        }
    }
    return best;
}

bool isCancelled(
    const std::shared_ptr<std::atomic_bool>& cancelled)
{
    return cancelled && cancelled->load(
        std::memory_order_relaxed);
}

bool shouldSkipDirectory(const QString& name)
{
    static const QSet<QString> excluded = {
        QStringLiteral(".git"),
        QStringLiteral(".hg"),
        QStringLiteral(".svn"),
        QStringLiteral(".venv"),
        QStringLiteral("__pycache__"),
        QStringLiteral("node_modules"),
        QStringLiteral("venv")
    };
    return excluded.contains(name.toLower());
}

void scanDirectory(
    const QString& directoryPath,
    const QString& rootPath,
    QVector<IndexedFile>* files,
    QSet<QString>* seen,
    const std::shared_ptr<std::atomic_bool>& cancelled)
{
    if (isCancelled(cancelled)) {
        return;
    }
    QDir directory(directoryPath);
    const QFileInfoList entries =
        directory.entryInfoList(
            QDir::Dirs | QDir::Files
                | QDir::NoDotAndDotDot,
            QDir::Name);
    for (const QFileInfo& entry : entries) {
        if (isCancelled(cancelled)) {
            return;
        }
        if (entry.isDir()) {
            if (!entry.isSymLink()
                && !shouldSkipDirectory(entry.fileName())) {
                scanDirectory(
                    entry.absoluteFilePath(), rootPath,
                    files, seen, cancelled);
            }
            continue;
        }
        if (!entry.isFile()
            || !isMarkdownPath(entry.fileName())
            || entry.size() > kMaximumReadBytes) {
            continue;
        }
        const QString path =
            lexicalPath(entry.absoluteFilePath());
        const QString key = pathKey(path);
        if (key.isEmpty() || seen->contains(key)) {
            continue;
        }
        seen->insert(key);
        files->append({
            path,
            rootPath,
            entry.size(),
            entry.lastModified().toMSecsSinceEpoch()
        });
    }
}

QStringList normalizedRoots(const QStringList& rootPaths)
{
    QSet<QString> seen;
    QStringList result;
    for (const QString& rootPath : rootPaths) {
        const QFileInfo info(rootPath);
        if (!info.exists() || !info.isDir()) {
            continue;
        }
        const QString path =
            lexicalPath(info.absoluteFilePath());
        const QString key = pathKey(path);
        if (!key.isEmpty() && !seen.contains(key)) {
            seen.insert(key);
            result.append(path);
        }
    }
    std::sort(
        result.begin(), result.end(),
        [](const QString& left, const QString& right) {
            return QString::localeAwareCompare(left, right) < 0;
        });
    return result;
}

QString rootsKey(const QStringList& roots)
{
    return roots.join(QLatin1Char('\n'));
}

void appendGrouped(
    QVector<MarkdownRelationEntry>* entries,
    QHash<QString, int>* entryIndex,
    MarkdownRelationEntry entry)
{
    const QString key = entry.resolved
        ? pathKey(entry.notePath)
        : QStringLiteral("unresolved:")
              + entry.label.toLower();
    if (entryIndex->contains(key)) {
        MarkdownRelationEntry& existing =
            (*entries)[(*entryIndex)[key]];
        existing.references.append(entry.references);
        existing.occurrences = existing.references.size();
        return;
    }
    entryIndex->insert(key, entries->size());
    entries->append(entry);
}

MarkdownRelationEntry createEntry(
    const QString& sourcePath,
    const QString& targetPath,
    const QString& title,
    const QString& label,
    const QString& fragment,
    int line,
    bool wikiLink,
    bool incoming = false)
{
    MarkdownRelationEntry entry;
    entry.sourcePath = sourcePath;
    entry.targetPath = targetPath;
    entry.notePath = incoming ? sourcePath : targetPath;
    entry.resolved = !targetPath.isEmpty();
    entry.label = label.trimmed();
    entry.fragment = fragment.trimmed();
    entry.line = line;
    entry.wikiLink = wikiLink;
    MarkdownRelationReference reference;
    reference.sourcePath = sourcePath;
    reference.targetPath = targetPath;
    reference.label = entry.label;
    reference.fragment = entry.fragment;
    reference.line = line;
    reference.resolved = entry.resolved;
    reference.wikiLink = wikiLink;
    entry.references.append(reference);
    entry.title = entry.resolved
        ? title
        : (entry.label.isEmpty()
               ? QStringLiteral("未解析链接")
               : entry.label);
    if (entry.title.isEmpty() && entry.resolved) {
        entry.title =
            QFileInfo(entry.notePath).completeBaseName();
    }
    return entry;
}

void sortRelations(QVector<MarkdownRelationEntry>* entries)
{
    std::sort(
        entries->begin(), entries->end(),
        [](const MarkdownRelationEntry& left,
           const MarkdownRelationEntry& right) {
            const int titleCompare =
                QString::localeAwareCompare(
                    left.title, right.title);
            if (titleCompare != 0) {
                return titleCompare < 0;
            }
            return QString::localeAwareCompare(
                       left.notePath, right.notePath)
                < 0;
        });
}
} // namespace

struct MarkdownRelationsIndex::Data
{
    QString rootsKey;
    QHash<QString, FileRecord> records;
    QStringList order;
};

MarkdownRelationsIndex::MarkdownRelationsIndex()
    : m_data(std::make_unique<Data>())
{
}

MarkdownRelationsIndex::~MarkdownRelationsIndex() = default;

MarkdownRelationsResult MarkdownRelationsIndex::refresh(
    const QStringList& rootPaths,
    const QString& currentPath,
    const QString& currentTitle,
    const QString& currentContent,
    const std::shared_ptr<std::atomic_bool>& cancelled)
{
    MarkdownRelationsResult result;
    result.currentPath = normalizedPath(currentPath);
    result.currentTitle = currentTitle.trimmed();

    const QStringList roots = normalizedRoots(rootPaths);
    const QString currentRootsKey = rootsKey(roots);
    if (m_data->rootsKey != currentRootsKey) {
        m_data->records.clear();
        m_data->rootsKey = currentRootsKey;
    }

    QVector<IndexedFile> files;
    QSet<QString> seen;
    for (const QString& root : roots) {
        scanDirectory(
            root, root, &files, &seen, cancelled);
        if (isCancelled(cancelled)) {
            result.cancelled = true;
            return result;
        }
    }
    std::sort(
        files.begin(), files.end(),
        [](const IndexedFile& left, const IndexedFile& right) {
            return QString::localeAwareCompare(
                       left.path, right.path) < 0;
        });

    QHash<QString, FileRecord> refreshed;
    refreshed.reserve(files.size());
    QStringList refreshedOrder;
    refreshedOrder.reserve(files.size());
    for (const IndexedFile& file : files) {
        if (isCancelled(cancelled)) {
            result.cancelled = true;
            return result;
        }
        const QString key = pathKey(file.path);
        refreshedOrder.append(key);
        const auto existing =
            m_data->records.constFind(key);
        if (existing != m_data->records.cend()
            && existing->size == file.size
            && existing->modified == file.modified) {
            refreshed.insert(key, existing.value());
            ++result.reusedNotes;
            continue;
        }
        const QString content =
            readDocument(file.path);
        refreshed.insert(
            key,
            parseFileRecord(
                file.path, file.rootPath, content,
                QString(), file.size, file.modified));
        ++result.parsedNotes;
    }
    m_data->records = std::move(refreshed);
    m_data->order = std::move(refreshedOrder);
    result.scannedNotes = m_data->records.size();

    const QString currentKey = pathKey(result.currentPath);
    const qint64 currentByteSize =
        currentContent.toUtf8().size();
    std::unique_ptr<FileRecord> currentRecord;
    if (!result.currentPath.isEmpty()) {
        const auto cached =
            m_data->records.constFind(currentKey);
        if (cached != m_data->records.cend()
            && cached->size == currentByteSize
            && cached->contentHash == qHash(currentContent)) {
            currentRecord =
                std::make_unique<FileRecord>(cached.value());
            currentRecord->title =
                result.currentTitle.isEmpty()
                ? cached->title
                : result.currentTitle;
            currentRecord->aliases = recordAliases(
                currentRecord->path,
                rootPathForFile(currentRecord->path, roots),
                currentRecord->title);
        } else {
            currentRecord = std::make_unique<FileRecord>(
                parseFileRecord(
                    result.currentPath,
                    rootPathForFile(result.currentPath, roots),
                    currentContent,
                    result.currentTitle,
                    currentByteSize,
                    -1));
            ++result.parsedNotes;
        }
    } else if (!currentContent.isEmpty()) {
        currentRecord = std::make_unique<FileRecord>(
            parseFileRecord(
                QString(), QString(), currentContent,
                result.currentTitle,
                currentByteSize, -1));
        ++result.parsedNotes;
    }

    QHash<QString, QString> byPath;
    QHash<QString, QString> byAlias;
    QHash<QString, QString> titles;
    QHash<QString, QString> sourcePaths;
    byPath.reserve(m_data->records.size() + 1);
    byAlias.reserve(m_data->records.size() * 3 + 1);
    titles.reserve(m_data->records.size() + 1);
    sourcePaths.reserve(m_data->records.size() + 1);

    const auto addNode =
        [&byPath, &byAlias, &titles, &sourcePaths](
            const FileRecord& record) {
        if (record.key.isEmpty()) {
            return;
        }
        byPath.insert(record.key, record.path);
        titles.insert(record.key, record.title);
        sourcePaths.insert(record.key, record.path);
        for (const QString& alias : record.aliases) {
            const QString key = aliasKey(alias);
            if (!key.isEmpty()
                && !byAlias.contains(key)) {
                byAlias.insert(key, record.path);
            }
        }
    };

    for (const QString& key : m_data->order) {
        if (!currentKey.isEmpty() && key == currentKey) {
            continue;
        }
        addNode(m_data->records[key]);
    }
    if (currentRecord) {
        addNode(*currentRecord);
    } else if (!result.currentPath.isEmpty()) {
        const QString key = pathKey(result.currentPath);
        byPath.insert(key, result.currentPath);
        titles.insert(
            key,
            result.currentTitle.isEmpty()
                ? QFileInfo(
                      result.currentPath).completeBaseName()
                : result.currentTitle);
    }
    if (result.currentTitle.isEmpty()) {
        result.currentTitle =
            titles.value(currentKey);
        if (result.currentTitle.isEmpty()) {
            result.currentTitle =
                QFileInfo(result.currentPath).completeBaseName();
        }
    }

    QHash<QString, int> outgoingIndex;
    const auto appendOutgoing =
        [&](const FileRecord& sourceRecord,
            const ParsedLink& link) {
            const QString cleanTarget =
                decodedLinkTarget(link.target);
            if (cleanTarget.isEmpty()
                || isExternalTarget(cleanTarget)) {
                return;
            }
            const QString resolved = link.wikiLink
                ? resolveWikiTarget(
                      sourceRecord.path, link.target,
                      byAlias, byPath)
                : resolvePathTarget(
                      sourceRecord.path, link.target,
                      byPath);
            if (!resolved.isEmpty()
                && pathKey(resolved) == currentKey) {
                return;
            }
            const QString targetTitle =
                resolved.isEmpty()
                ? QString()
                : titles.value(pathKey(resolved));
            appendGrouped(
                &result.outlinks, &outgoingIndex,
                createEntry(
                    result.currentPath, resolved,
                    targetTitle, link.label, link.fragment,
                    link.line, link.wikiLink));
        };

    if (currentRecord) {
        for (const ParsedLink& link : currentRecord->links) {
            if (isCancelled(cancelled)) {
                result.cancelled = true;
                return result;
            }
            appendOutgoing(*currentRecord, link);
        }
    }

    // Rebuild backlink entries from the reverse index. The reverse index
    // records only parsed links, so the source file never needs to be read
    // or parsed a second time.
    QHash<QString, int> incomingIndex;
    QHash<QString, QVector<QPair<QString, ParsedLink>>> inverseBySource;
    const auto addInverse =
        [&](const FileRecord& record) {
            for (const ParsedLink& link : record.links) {
                const QString resolved = link.wikiLink
                    ? resolveWikiTarget(
                          record.path, link.target,
                          byAlias, byPath)
                    : resolvePathTarget(
                          record.path, link.target, byPath);
                const QString targetId = pathKey(resolved);
                if (!targetId.isEmpty()) {
                    inverseBySource[targetId].append(
                        {record.key, link});
                }
            }
        };
    for (const QString& key : m_data->order) {
        const FileRecord& record =
            m_data->records[key];
        if (!currentKey.isEmpty()
            && record.key == currentKey) {
            continue;
        }
        addInverse(record);
    }
    if (isCancelled(cancelled)) {
        result.cancelled = true;
        return result;
    }
    const auto backlinkLinks =
        inverseBySource.value(currentKey);
    for (const auto& item : backlinkLinks) {
        const QString sourceId = item.first;
        const ParsedLink& link = item.second;
        if (sourceId.isEmpty() || sourceId == currentKey) {
            continue;
        }
        appendGrouped(
            &result.backlinks, &incomingIndex,
            createEntry(
                sourcePaths.value(sourceId),
                result.currentPath,
                titles.value(sourceId),
                link.label, link.fragment, link.line,
                link.wikiLink, true));
    }

    sortRelations(&result.backlinks);
    sortRelations(&result.outlinks);
    return result;
}

MarkdownRelationsResult collectMarkdownRelations(
    const QStringList& rootPaths,
    const QString& currentPath,
    const QString& currentTitle,
    const QString& currentContent)
{
    MarkdownRelationsIndex index;
    return index.refresh(
        rootPaths, currentPath, currentTitle, currentContent);
}
