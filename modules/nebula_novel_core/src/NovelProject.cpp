#include <nebula/novel/NovelProject.h>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace Nebula::Novel {
namespace {

constexpr qint64 kMaximumIndexedBytes = 4 * 1024 * 1024;
constexpr qint64 kMaximumStagedFileBytes = 5 * 1024 * 1024;
constexpr qint64 kMaximumStagedRunBytes = 20 * 1024 * 1024;
constexpr int kMaximumStagedFiles = 500;

QString translate(const char* text)
{
    return QCoreApplication::translate("Nebula::Novel::Project", text);
}

QString normalizedPath(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return QDir::cleanPath(QDir::fromNativeSeparators(
        canonical.isEmpty() ? info.absoluteFilePath() : canonical));
}

Qt::CaseSensitivity pathSensitivity()
{
#ifdef Q_OS_WIN
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

bool pathIsInside(const QString& path, const QString& directory)
{
    const QString child = normalizedPath(path);
    const QString parent = normalizedPath(directory);
    if (child.isEmpty() || parent.isEmpty()) {
        return false;
    }
    if (QString::compare(child, parent, pathSensitivity()) == 0) {
        return true;
    }
    const QString prefix = parent.endsWith(QLatin1Char('/'))
        ? parent : parent + QLatin1Char('/');
    return child.startsWith(prefix, pathSensitivity());
}

QByteArray fileSha256(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    while (!file.atEnd()) {
        hash.addData(file.read(64 * 1024));
    }
    return hash.result();
}

QString prettyHash(const QByteArray& hash)
{
    return QString::fromLatin1(hash.toHex());
}

bool writeBytesAtomic(
    const QString& path,
    const QByteArray& content,
    QString* error)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
        if (error) {
            *error = translate("无法创建目录：%1")
                         .arg(QDir::toNativeSeparators(
                             QFileInfo(path).absolutePath()));
        }
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    if (file.write(content) != content.size() || !file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}

bool writeTextAtomic(
    const QString& path,
    const QString& content,
    QString* error)
{
    return writeBytesAtomic(path, content.toUtf8(), error);
}

QString readTextFile(const QString& path, qint64 maximumBytes)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.read(maximumBytes));
}

QStringList parseInlineList(QString value)
{
    value = value.trimmed();
    if (value.startsWith(QLatin1Char('['))
        && value.endsWith(QLatin1Char(']'))) {
        value = value.mid(1, value.size() - 2);
    }
    QStringList result;
    for (QString item : value.split(QLatin1Char(','))) {
        item = item.trimmed();
        if ((item.startsWith(QLatin1Char('"'))
             && item.endsWith(QLatin1Char('"')))
            || (item.startsWith(QLatin1Char('\''))
                && item.endsWith(QLatin1Char('\'')))) {
            item = item.mid(1, item.size() - 2);
        }
        if (!item.isEmpty() && !result.contains(item)) {
            result.append(item);
        }
    }
    return result;
}

void parseMetadata(
    const QString& content,
    QString* body,
    QString* title,
    QString* type,
    QString* status,
    QStringList* aliases,
    QStringList* tags)
{
    *body = content;
    if (!content.startsWith(QStringLiteral("---"))) {
        return;
    }
    const int firstNewline = content.indexOf(QLatin1Char('\n'));
    if (firstNewline < 0) {
        return;
    }
    const int closing = content.indexOf(
        QStringLiteral("\n---"), firstNewline + 1);
    if (closing < 0) {
        return;
    }
    const QString header =
        content.mid(firstNewline + 1, closing - firstNewline - 1);
    int bodyOffset = closing + 4;
    if (bodyOffset < content.size()
        && content.at(bodyOffset) == QLatin1Char('\n')) {
        ++bodyOffset;
    }
    *body = content.mid(bodyOffset);
    const QStringList lines = header.split(QLatin1Char('\n'));
    for (const QString& rawLine : lines) {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))) {
            continue;
        }
        const int separator = line.indexOf(QLatin1Char(':'));
        if (separator <= 0) {
            continue;
        }
        const QString key = line.left(separator).trimmed().toLower();
        const QString value = line.mid(separator + 1).trimmed();
        if (key == QStringLiteral("title")) {
            *title = value;
        } else if (key == QStringLiteral("type")) {
            *type = value;
        } else if (key == QStringLiteral("status")) {
            *status = value;
        } else if (key == QStringLiteral("aliases")
                   || key == QStringLiteral("alias")) {
            *aliases = parseInlineList(value);
        } else if (key == QStringLiteral("tags")
                   || key == QStringLiteral("tag")) {
            *tags = parseInlineList(value);
        }
    }
}

QString firstHeading(const QString& markdown)
{
    static const QRegularExpression heading(
        QStringLiteral("^\\s{0,3}#{1,6}\\s+(.+?)\\s*#*\\s*$"),
        QRegularExpression::MultilineOption);
    const QRegularExpressionMatch match = heading.match(markdown);
    return match.hasMatch() ? match.captured(1).trimmed() : QString();
}

QString typeFromPath(const QString& relativePath)
{
    const QString folder = relativePath.section(QLatin1Char('/'), 0, 0);
    if (folder.contains(QStringLiteral("人物"))) {
        return QStringLiteral("character");
    }
    if (folder.contains(QStringLiteral("世界"))) {
        return QStringLiteral("world");
    }
    if (folder.contains(QStringLiteral("情节"))) {
        return QStringLiteral("plot");
    }
    if (folder.contains(QStringLiteral("大纲"))) {
        return QStringLiteral("outline");
    }
    if (folder.contains(QStringLiteral("正文"))) {
        return QStringLiteral("chapter");
    }
    if (folder.contains(QStringLiteral("审校"))) {
        return QStringLiteral("review");
    }
    if (folder.contains(QStringLiteral("构思"))) {
        return QStringLiteral("concept");
    }
    if (folder.contains(QStringLiteral("项目"))) {
        return QStringLiteral("bible");
    }
    if (folder.contains(QStringLiteral("素材"))) {
        return QStringLiteral("material");
    }
    return QStringLiteral("note");
}

QString aliasKey(QString value)
{
    value = QDir::fromNativeSeparators(value).trimmed();
    while (value.startsWith(QLatin1Char('/'))) {
        value.remove(0, 1);
    }
    const QString suffix = QFileInfo(value).suffix().toLower();
    if (suffix == QStringLiteral("md")
        || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown")) {
        value.chop(suffix.size() + 1);
    }
#ifdef Q_OS_WIN
    value = value.toLower();
#endif
    return value;
}

QString compactExcerpt(const QString& content, int position)
{
    const int start = qMax(0, position - 70);
    QString excerpt = content.mid(start, 180).simplified();
    if (start > 0) {
        excerpt.prepend(QStringLiteral("…"));
    }
    if (position + 110 < content.size()) {
        excerpt.append(QStringLiteral("…"));
    }
    return excerpt;
}

QString projectSkillInstructions(
    const QString& title,
    const QString& premise)
{
    return QStringLiteral(
               "# 小说项目工作流：%1\n\n"
               "这是当前小说的项目级 Skill。先读取项目摘要和相关双链笔记，"
               "再分阶段生成内容。\n\n"
               "## 工作顺序\n\n"
               "1. 故事概念与创作约束。\n"
               "2. 世界规则、人物小传、人物关系和角色弧光。\n"
               "3. 主线、支线、冲突升级、伏笔和时间线。\n"
               "4. 分卷大纲、章节大纲和场景节拍。\n"
               "5. 单章正文。\n"
               "6. 连续性、人物动机、节奏和文风审校。\n\n"
               "## 必须遵守\n\n"
               "- Markdown 文件是唯一真相源；正式设定必须清晰标记。\n"
               "- 使用 `[[双链]]` 关联人物、地点、事件、伏笔和大纲。\n"
               "- 不要重复已经确认的 canon 设定，也不要静默改写它。\n"
               "- 需要背景时优先利用反链和出链获取上下文。\n"
               "- 全部新文件先通过 `novel_stage_note` 写入运行沙箱。\n"
               "- 不要声称已经写入正式小说目录；最终应用由用户确认。\n"
               "- 遇到设定冲突时列出冲突、证据和推荐解决方案。\n"
               "- 生成长篇内容时按章节拆分文件，不把整本小说塞进一个文件。\n\n"
               "## 原始构想\n\n%2\n")
        .arg(title, premise.trimmed());
}

} // namespace

Project::Project() = default;

Project::Project(QString rootPath)
    : m_rootPath(normalizedPath(rootPath))
{
}

bool Project::create(
    const QString& rootPath,
    const QString& title,
    const QString& premise,
    const QString& genre,
    const QString& audience,
    const QString& targetLength,
    QString* error)
{
    if (error) {
        error->clear();
    }
    const QString root = normalizedPath(rootPath);
    const QString cleanTitle = title.trimmed();
    if (root.isEmpty() || cleanTitle.isEmpty()) {
        if (error) {
            *error = translate("小说目录和书名不能为空。");
        }
        return false;
    }
    const QFileInfo rootInfo(root);
    if (rootInfo.exists()
        && !QDir(root).entryList(
                     QDir::AllEntries | QDir::NoDotAndDotDot
                         | QDir::Hidden,
                     QDir::Name)
                .isEmpty()) {
        if (error) {
            *error = translate("目标目录不是空目录，已拒绝初始化小说项目。");
        }
        return false;
    }
    if (!QDir().mkpath(root)) {
        if (error) {
            *error = translate("无法创建小说项目目录：%1")
                         .arg(QDir::toNativeSeparators(root));
        }
        return false;
    }

    const QString now = QDateTime::currentDateTimeUtc().toString(
        Qt::ISODate);
    QJsonObject metadata;
    metadata.insert(QStringLiteral("schemaVersion"), 1);
    metadata.insert(QStringLiteral("title"), cleanTitle);
    metadata.insert(QStringLiteral("genre"), genre.trimmed());
    metadata.insert(QStringLiteral("audience"), audience.trimmed());
    metadata.insert(QStringLiteral("targetLength"), targetLength.trimmed());
    metadata.insert(QStringLiteral("status"), QStringLiteral("planning"));
    metadata.insert(QStringLiteral("createdAt"), now);
    metadata.insert(QStringLiteral("updatedAt"), now);

    m_rootPath = root;
    m_title = cleanTitle;
    m_metadata = metadata;
    if (!writeInitialProject(
            premise, genre, audience, targetLength, error)) {
        return false;
    }
    if (!writeTextAtomic(
            QDir(root).filePath(QStringLiteral(".nebula/novel.json")),
            QString::fromUtf8(
                QJsonDocument(metadata).toJson(QJsonDocument::Indented)),
            error)) {
        return false;
    }
    return load(error);
}

bool Project::load(QString* error)
{
    if (error) {
        error->clear();
    }
    const QString root = normalizedPath(m_rootPath);
    const QString metadataPath =
        QDir(root).filePath(QStringLiteral(".nebula/novel.json"));
    QFile metadataFile(metadataPath);
    if (root.isEmpty() || !metadataFile.open(QIODevice::ReadOnly)) {
        m_valid = false;
        if (error) {
            *error = translate("所选目录不是 Nebula 小说项目。");
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(metadataFile.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        m_valid = false;
        if (error) {
            *error = translate("小说项目清单无效：%1")
                         .arg(parseError.errorString());
        }
        return false;
    }
    m_rootPath = root;
    m_metadata = document.object();
    m_title = m_metadata.value(QStringLiteral("title")).toString().trimmed();
    if (m_title.isEmpty()) {
        m_title = QFileInfo(root).fileName();
    }
    if (!refresh(error)) {
        m_valid = false;
        return false;
    }

    m_activeRunId.clear();
    m_activeRunState = QJsonObject();
    const QDir runsDir(QDir(root).filePath(QStringLiteral(".nebula/runs")));
    const QFileInfoList runs = runsDir.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot,
        QDir::Time);
    for (const QFileInfo& run : runs) {
        const QString statePath =
            QDir(run.absoluteFilePath()).filePath(QStringLiteral("run.json"));
        QFile stateFile(statePath);
        if (!stateFile.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonDocument state =
            QJsonDocument::fromJson(stateFile.readAll());
        if (!state.isObject()) {
            continue;
        }
        const QJsonObject object = state.object();
        if (object.value(QStringLiteral("status")).toString()
            == QStringLiteral("applied")) {
            continue;
        }
        if (resumeRun(run.fileName())) {
            break;
        }
    }
    m_valid = true;
    return true;
}

bool Project::refresh(QString* error)
{
    if (error) {
        error->clear();
    }
    const QString root = normalizedPath(m_rootPath);
    if (root.isEmpty() || !QDir(root).exists()) {
        if (error) {
            *error = translate("小说项目目录不存在。");
        }
        return false;
    }

    QVector<Note> notes;
    QDirIterator iterator(
        root,
        QDir::Files | QDir::NoDotAndDotDot,
        QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QFileInfo info(path);
        const QString relative =
            QDir::fromNativeSeparators(QDir(root).relativeFilePath(path));
        if (relative.startsWith(QStringLiteral(".nebula/"))) {
            continue;
        }
        if (info.isSymLink()
            || info.size() > kMaximumIndexedBytes) {
            continue;
        }
        const QString suffix = info.suffix().toLower();
        if (suffix != QStringLiteral("md")
            && suffix != QStringLiteral("markdown")
            && suffix != QStringLiteral("mdown")) {
            continue;
        }
        QString body;
        QString title;
        QString type;
        QString status;
        QStringList aliases;
        QStringList tags;
        const QString content = readTextFile(path, kMaximumIndexedBytes);
        parseMetadata(
            content, &body, &title, &type, &status, &aliases, &tags);
        if (title.isEmpty()) {
            title = firstHeading(body);
        }
        if (title.isEmpty()) {
            title = info.completeBaseName();
        }
        if (type.isEmpty()) {
            type = typeFromPath(relative);
        }
        if (status.isEmpty()) {
            status = QStringLiteral("draft");
        }
        Note note;
        note.path = relative;
        note.title = title;
        note.type = type.toLower();
        note.status = status.toLower();
        note.aliases = aliases;
        note.tags = tags;
        note.size = info.size();
        note.sha256 = fileSha256(path);
        notes.append(note);
    }
    std::sort(
        notes.begin(), notes.end(),
        [](const Note& left, const Note& right) {
            return QString::localeAwareCompare(left.path, right.path) < 0;
        });
    m_notes = std::move(notes);
    return true;
}

QString Project::rootPath() const
{
    return m_rootPath;
}

bool Project::isValid() const
{
    return m_valid;
}

QString Project::title() const
{
    return m_title;
}

QJsonObject Project::metadata() const
{
    return m_metadata;
}

const QVector<Note>& Project::notes() const
{
    return m_notes;
}

const Note* Project::findNote(const QString& pathOrTitle) const
{
    QString candidate = QDir::fromNativeSeparators(pathOrTitle.trimmed());
    while (candidate.startsWith(QStringLiteral("./"))) {
        candidate.remove(0, 2);
    }
    const QString key = aliasKey(candidate);
    for (const Note& note : m_notes) {
        if (aliasKey(note.path) == key
            || aliasKey(note.title) == key
            || aliasKey(QFileInfo(note.path).completeBaseName()) == key) {
            return &note;
        }
        for (const QString& alias : note.aliases) {
            if (aliasKey(alias) == key) {
                return &note;
            }
        }
    }
    return nullptr;
}

QVector<SearchHit> Project::search(
    const QString& query,
    const QString& type,
    int limit) const
{
    const QString needle = query.trimmed();
    if (needle.isEmpty()) {
        return {};
    }
    const QStringList rawTerms = needle.split(
        QRegularExpression(QStringLiteral("[\\s,，;；、|]+")),
        Qt::SkipEmptyParts);
    QStringList terms;
    for (QString term : rawTerms) {
        term = term.trimmed().toLower();
        if (!term.isEmpty() && !terms.contains(term)) {
            terms.append(term);
        }
    }
    if (terms.isEmpty()) {
        return {};
    }
    const QString loweredFullQuery = needle.toLower();
    const QString typeFilter = type.trimmed().toLower();
    QVector<SearchHit> hits;
    for (const Note& note : m_notes) {
        if (!typeFilter.isEmpty() && note.type != typeFilter) {
            continue;
        }
        const QString content = readTextFile(
            absolutePathFor(note.path), kMaximumIndexedBytes);
        const QString titleHaystack = note.title.toLower();
        const QString pathHaystack = note.path.toLower();
        const QString contentHaystack = content.toLower();
        int score = 0;
        int matchedTerms = 0;
        int excerptStart = -1;
        for (const QString& term : terms) {
            int termScore = 0;
            if (!term.isEmpty() && titleHaystack.contains(term)) {
                termScore += 12;
            }
            if (!term.isEmpty() && pathHaystack.contains(term)) {
                termScore += 8;
            }
            int start = term.isEmpty()
                ? -1 : contentHaystack.indexOf(term);
            if (start >= 0) {
                termScore += 5;
                if (excerptStart < 0 || start < excerptStart) {
                    excerptStart = start;
                }
                int occurrences = 0;
                while (start >= 0 && occurrences < 8) {
                    ++occurrences;
                    start = contentHaystack.indexOf(
                        term, start + term.size());
                }
                termScore += occurrences;
            }
            if (termScore > 0) {
                ++matchedTerms;
                score += termScore;
            }
        }
        if (matchedTerms == 0) {
            continue;
        }
        score += matchedTerms * 20;
        if (contentHaystack.contains(loweredFullQuery)) {
            score += 15;
        }
        SearchHit hit;
        hit.note = note;
        hit.score = score;
        hit.excerpt = excerptStart >= 0
            ? compactExcerpt(content, excerptStart)
            : note.path;
        hits.append(hit);
    }
    std::sort(
        hits.begin(), hits.end(),
        [](const SearchHit& left, const SearchHit& right) {
            if (left.score != right.score) {
                return left.score > right.score;
            }
            return QString::localeAwareCompare(
                       left.note.path, right.note.path) < 0;
        });
    if (hits.size() > qMax(1, limit)) {
        hits.resize(qMax(1, limit));
    }
    return hits;
}

QString Project::read(
    const QString& path,
    int maximumCharacters,
    QString* error) const
{
    if (error) {
        error->clear();
    }
    const Note* note = findNote(path);
    if (!note) {
        if (error) {
            *error = translate("小说项目中没有这个笔记：%1").arg(path);
        }
        return QString();
    }
    const QString content = readTextFile(
        absolutePathFor(note->path), kMaximumIndexedBytes);
    if (content.isEmpty() && note->size > 0) {
        if (error) {
            *error = translate("无法读取笔记：%1").arg(note->path);
        }
        return QString();
    }
    return content.left(qBound(1000, maximumCharacters, 200000));
}

QVector<Relation> Project::relations(
    const QString& path,
    int depth,
    QString* error) const
{
    if (error) {
        error->clear();
    }
    const Note* start = findNote(path);
    if (!start) {
        if (error) {
            *error = translate("小说项目中没有这个笔记：%1").arg(path);
        }
        return {};
    }
    struct Edge {
        QString from;
        QString to;
        QString label;
        QString fragment;
        int line = 0;
        bool resolved = true;
    };
    QVector<Edge> edges;
    QHash<QString, QVector<QString>> adjacency;
    QHash<QString, QString> canonicalPath;
    for (const Note& note : m_notes) {
        canonicalPath.insert(note.path.toLower(), note.path);
    }
    for (const Note& note : m_notes) {
        const QString content = readTextFile(
            absolutePathFor(note.path), kMaximumIndexedBytes);
        for (const LinkReference& link : parseLinks(content)) {
            const QString target = resolveLink(note.path, link.target);
            Edge edge;
            edge.from = note.path;
            edge.to = target;
            edge.label = link.label;
            edge.fragment = link.fragment;
            edge.line = link.line;
            edge.resolved = !target.isEmpty();
            edges.append(edge);
            if (edge.resolved) {
                adjacency[edge.from].append(edge.to);
                adjacency[edge.to].append(edge.from);
            }
        }
    }

    const int maximumDepth = qBound(1, depth, 3);
    QHash<QString, int> depths;
    depths.insert(start->path, 0);
    QVector<QString> queue{start->path};
    for (int index = 0; index < queue.size(); ++index) {
        const QString current = queue.at(index);
        const int currentDepth = depths.value(current);
        if (currentDepth >= maximumDepth) {
            continue;
        }
        for (const QString& next : adjacency.value(current)) {
            if (depths.contains(next)) {
                continue;
            }
            depths.insert(next, currentDepth + 1);
            queue.append(next);
        }
    }

    QVector<Relation> result;
    QSet<QString> seen;
    for (const Edge& edge : edges) {
        QString relatedPath;
        QString direction;
        int edgeDepth = 0;
        if (edge.from == start->path) {
            relatedPath = edge.to;
            direction = QStringLiteral("outlink");
            edgeDepth = 1;
        } else if (edge.resolved && edge.to == start->path) {
            relatedPath = edge.from;
            direction = QStringLiteral("backlink");
            edgeDepth = 1;
        } else if (edge.resolved
                   && depths.contains(edge.from)
                   && depths.contains(edge.to)) {
            const int fromDepth = depths.value(edge.from);
            const int toDepth = depths.value(edge.to);
            if (fromDepth == toDepth + 1) {
                relatedPath = edge.from;
                direction = QStringLiteral("backlink");
                edgeDepth = fromDepth;
            } else if (toDepth == fromDepth + 1) {
                relatedPath = edge.to;
                direction = QStringLiteral("outlink");
                edgeDepth = toDepth;
            } else {
                continue;
            }
        } else {
            continue;
        }
        if (relatedPath.isEmpty()) {
            relatedPath = edge.label;
        }
        if (!edge.resolved && edgeDepth == 1) {
            relatedPath = edge.to;
            direction = QStringLiteral("outlink");
        }
        const QString resolvedPath =
            canonicalPath.value(relatedPath.toLower(), relatedPath);
        const QString key =
            QStringLiteral("%1|%2|%3")
                .arg(resolvedPath, direction).arg(edge.line);
        if (seen.contains(key)) {
            continue;
        }
        seen.insert(key);
        Relation relation;
        relation.path = resolvedPath;
        relation.label = edge.label;
        relation.fragment = edge.fragment;
        relation.direction = direction;
        relation.line = edge.line;
        relation.depth = edgeDepth > 0 ? edgeDepth : 1;
        relation.resolved = edge.resolved;
        result.append(relation);
    }
    std::sort(
        result.begin(), result.end(),
        [](const Relation& left, const Relation& right) {
            if (left.depth != right.depth) {
                return left.depth < right.depth;
            }
            if (left.direction != right.direction) {
                return left.direction < right.direction;
            }
            return QString::localeAwareCompare(
                       left.path, right.path) < 0;
        });
    return result;
}

QString Project::summaryMarkdown() const
{
    QHash<QString, int> types;
    int canonCount = 0;
    for (const Note& note : m_notes) {
        ++types[note.type];
        if (note.status == QStringLiteral("canon")) {
            ++canonCount;
        }
    }
    QString result = QStringLiteral(
                         "# %1\n\n"
                         "- 路径：`%2`\n"
                         "- 笔记：%3\n"
                         "- canon：%4\n")
                         .arg(
                             m_title,
                             QDir::toNativeSeparators(m_rootPath))
                         .arg(m_notes.size())
                         .arg(canonCount);
    QStringList typeParts;
    QStringList typeKeys = types.keys();
    std::sort(typeKeys.begin(), typeKeys.end());
    for (const QString& key : typeKeys) {
        typeParts.append(QStringLiteral("%1 %2").arg(key).arg(types.value(key)));
    }
    if (!typeParts.isEmpty()) {
        result += QStringLiteral("- 类型：%1\n").arg(typeParts.join(
            QStringLiteral(" · ")));
    }
    result += QStringLiteral("\n## 当前运行\n\n");
    if (m_activeRunId.isEmpty()) {
        result += QStringLiteral("尚未创建 AI 运行。\n");
    } else {
        result += QStringLiteral("- Run：`%1`\n- 状态：%2\n- 待应用文件：%3\n")
                      .arg(
                          m_activeRunId,
                          m_activeRunState.value(QStringLiteral("status"))
                              .toString(),
                          QString::number(stagedFiles().size()));
    }
    return result;
}

QString Project::aiContext() const
{
    QString result = QStringLiteral(
                         "## Active Novel Project\n\n"
                         "项目：%1\n"
                         "根目录：%2\n"
                         "已有笔记：%3\n\n")
                         .arg(
                             m_title,
                             QDir::toNativeSeparators(m_rootPath))
                         .arg(m_notes.size());
    result += QStringLiteral(
        "使用 `novel_project_summary` 获取项目状态，"
        "`novel_search` / `novel_read` / `novel_related` 获取上下文。"
        "所有新建或修改内容必须通过 `novel_stage_note` 写入当前运行沙箱。"
        "如需创建可复用写作方法，使用 `novel_stage_skill`；"
        "不要声称已经修改正式文件。\n\n");
    const int listed = qMin(m_notes.size(), 80);
    if (listed > 0) {
        result += QStringLiteral("### Indexed Notes\n\n");
        for (int index = 0; index < listed; ++index) {
            const Note& note = m_notes.at(index);
            result += QStringLiteral("- `%1` — %2 [%3/%4]\n")
                          .arg(note.path, note.title, note.type, note.status);
        }
        if (m_notes.size() > listed) {
            result += QStringLiteral("- …其余 %1 个笔记请使用搜索获取。\n")
                          .arg(m_notes.size() - listed);
        }
    }
    return result;
}

bool Project::beginRun(QString* error)
{
    if (error) {
        error->clear();
    }
    if (!m_valid) {
        if (error) {
            *error = translate("请先打开有效的小说项目。");
        }
        return false;
    }
    const QString id = QStringLiteral("%1-%2")
                           .arg(
                               QDateTime::currentDateTime().toString(
                                   QStringLiteral("yyyyMMdd-HHmmss")),
                               QUuid::createUuid()
                                   .toString(QUuid::WithoutBraces)
                                   .left(8));
    const QString runDir =
        QDir(m_rootPath).filePath(QStringLiteral(".nebula/runs/%1").arg(id));
    if (!QDir().mkpath(QDir(runDir).filePath(QStringLiteral("staged")))) {
        if (error) {
            *error = translate("无法创建小说运行目录。");
        }
        return false;
    }
    QJsonObject state;
    state.insert(QStringLiteral("schemaVersion"), 1);
    state.insert(QStringLiteral("runId"), id);
    state.insert(QStringLiteral("status"), QStringLiteral("running"));
    state.insert(
        QStringLiteral("createdAt"),
        QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    state.insert(QStringLiteral("project"), m_title);
    state.insert(QStringLiteral("noteCount"), m_notes.size());
    m_activeRunId = id;
    m_activeRunState = state;
    if (!writeRunState(state, error)) {
        m_activeRunId.clear();
        m_activeRunState = QJsonObject();
        return false;
    }
    return true;
}

bool Project::resumeRun(const QString& runId, QString* error)
{
    if (error) {
        error->clear();
    }
    static const QRegularExpression validId(
        QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{1,127}$"));
    if (!validId.match(runId).hasMatch()) {
        if (error) {
            *error = translate("小说运行 ID 无效。");
        }
        return false;
    }
    const QString runDir =
        QDir(m_rootPath).filePath(QStringLiteral(".nebula/runs/%1").arg(runId));
    QFile stateFile(QDir(runDir).filePath(QStringLiteral("run.json")));
    if (!stateFile.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = translate("无法读取小说运行状态。");
        }
        return false;
    }
    const QJsonDocument document =
        QJsonDocument::fromJson(stateFile.readAll());
    if (!document.isObject()) {
        if (error) {
            *error = translate("小说运行状态不是有效 JSON。");
        }
        return false;
    }
    m_activeRunId = runId;
    m_activeRunState = document.object();
    return true;
}

QString Project::activeRunId() const
{
    return m_activeRunId;
}

QString Project::activeRunDirectory() const
{
    if (m_activeRunId.isEmpty()) {
        return QString();
    }
    return QDir(m_rootPath).filePath(
        QStringLiteral(".nebula/runs/%1").arg(m_activeRunId));
}

bool Project::activeRunApplied() const
{
    return m_activeRunState.value(QStringLiteral("status")).toString()
        == QStringLiteral("applied");
}

QVector<StagedFile> Project::stagedFiles(QString* error) const
{
    if (error) {
        error->clear();
    }
    QVector<StagedFile> files;
    const QString stagedRoot =
        QDir(activeRunDirectory()).filePath(QStringLiteral("staged"));
    if (m_activeRunId.isEmpty() || !QDir(stagedRoot).exists()) {
        return files;
    }
    QDirIterator iterator(
        stagedRoot,
        QDir::Files | QDir::NoDotAndDotDot,
        QDirIterator::Subdirectories);
    while (iterator.hasNext()) {
        const QString path = iterator.next();
        const QFileInfo info(path);
        if (info.isSymLink()) {
            continue;
        }
        const QString relative =
            QDir::fromNativeSeparators(
                QDir(stagedRoot).relativeFilePath(path));
        QString pathError;
        if (normalizedRelativePath(relative, true, &pathError).isEmpty()) {
            continue;
        }
        StagedFile file;
        file.path = relative;
        file.size = info.size();
        file.sha256 = fileSha256(path);
        files.append(file);
    }
    std::sort(
        files.begin(), files.end(),
        [](const StagedFile& left, const StagedFile& right) {
            return QString::localeAwareCompare(left.path, right.path) < 0;
        });
    return files;
}

bool Project::stageFile(
    const QString& path,
    const QString& content,
    QString* error)
{
    if (error) {
        error->clear();
    }
    if (m_activeRunId.isEmpty() || activeRunApplied()) {
        if (error) {
            *error = translate("当前没有可写入的小说运行。");
        }
        return false;
    }
    const QString relative = normalizedRelativePath(path, true, error);
    if (relative.isEmpty()) {
        return false;
    }
    const QByteArray bytes = content.toUtf8();
    if (bytes.size() > kMaximumStagedFileBytes) {
        if (error) {
            *error = translate("单个生成文件不能超过 5 MB。");
        }
        return false;
    }
    const QVector<StagedFile> existing = stagedFiles();
    qint64 totalBytes = bytes.size();
    for (const StagedFile& file : existing) {
        if (file.path != relative) {
            totalBytes += file.size;
        }
    }
    if (existing.size() >= kMaximumStagedFiles
        || totalBytes > kMaximumStagedRunBytes) {
        if (error) {
            *error = translate("一次运行最多写入 500 个文件、总计 20 MB。");
        }
        return false;
    }
    const QString stagedRoot =
        QDir(activeRunDirectory()).filePath(QStringLiteral("staged"));
    const QString destination = QDir(stagedRoot).filePath(relative);
    if (!pathIsInside(QFileInfo(destination).absolutePath(), stagedRoot)) {
        if (error) {
            *error = translate("生成文件路径越界。");
        }
        return false;
    }
    return writeBytesAtomic(destination, bytes, error);
}

bool Project::stageSkill(
    const QString& id,
    const QString& name,
    const QString& description,
    const QString& instructions,
    QString* error)
{
    if (error) {
        error->clear();
    }
    static const QRegularExpression validId(
        QStringLiteral("^[a-z0-9][a-z0-9._-]{1,79}$"));
    const QString skillId = id.trimmed();
    if (!validId.match(skillId).hasMatch()) {
        if (error) {
            *error = translate(
                "Skill ID 只能包含小写字母、数字、点、下划线和连字符。");
        }
        return false;
    }
    if (name.trimmed().isEmpty() || instructions.trimmed().isEmpty()) {
        if (error) {
            *error = translate("Skill 名称和 SKILL.md 内容不能为空。");
        }
        return false;
    }
    QJsonObject publisher;
    publisher.insert(QStringLiteral("id"), QStringLiteral("novel-ai"));
    publisher.insert(QStringLiteral("name"), QStringLiteral("Novel AI"));
    QJsonObject manifest;
    manifest.insert(QStringLiteral("schemaVersion"), 1);
    manifest.insert(QStringLiteral("id"), skillId);
    manifest.insert(QStringLiteral("name"), name.trimmed());
    manifest.insert(QStringLiteral("version"), QStringLiteral("1.0.0"));
    manifest.insert(QStringLiteral("description"), description.trimmed());
    manifest.insert(QStringLiteral("publisher"), publisher);
    manifest.insert(QStringLiteral("minEditorVersion"), QStringLiteral("1.9.0"));
    manifest.insert(
        QStringLiteral("permissions"),
        QJsonArray{
            QStringLiteral("document.read"),
            QStringLiteral("document.write")});
    manifest.insert(
        QStringLiteral("files"),
        QJsonArray{
            QStringLiteral("manifest.json"),
            QStringLiteral("SKILL.md")});
    const QString base =
        QStringLiteral(".nebula/skills/%1").arg(skillId);
    if (!stageFile(
            base + QStringLiteral("/manifest.json"),
            QString::fromUtf8(
                QJsonDocument(manifest).toJson(QJsonDocument::Indented)),
            error)) {
        return false;
    }
    return stageFile(
        base + QStringLiteral("/SKILL.md"),
        instructions.trimmed() + QLatin1Char('\n'),
        error);
}

bool Project::applyActiveRun(QString* error)
{
    if (error) {
        error->clear();
    }
    if (m_activeRunId.isEmpty()) {
        if (error) {
            *error = translate("当前没有可应用的小说运行。");
        }
        return false;
    }
    if (activeRunApplied()) {
        if (error) {
            *error = translate("当前小说运行已经应用。");
        }
        return false;
    }
    const QVector<StagedFile> files = stagedFiles();
    if (files.isEmpty()) {
        if (error) {
            *error = translate("当前运行没有生成任何文件。");
        }
        return false;
    }
    qint64 totalBytes = 0;
    for (const StagedFile& file : files) {
        totalBytes += file.size;
    }
    if (files.size() > kMaximumStagedFiles
        || totalBytes > kMaximumStagedRunBytes) {
        if (error) {
            *error = translate("当前运行超过文件数量或大小限制。");
        }
        return false;
    }

    const QString stagedRoot =
        QDir(activeRunDirectory()).filePath(QStringLiteral("staged"));
    const QString backupRoot =
        QDir(m_rootPath).filePath(
            QStringLiteral(".nebula/backups/%1").arg(m_activeRunId));
    int applied = 0;
    for (const StagedFile& file : files) {
        QString pathError;
        const QString relative =
            normalizedRelativePath(file.path, true, &pathError);
        if (relative.isEmpty()) {
            if (error) {
                *error = pathError;
            }
            return false;
        }
        const QString source = QDir(stagedRoot).filePath(relative);
        const QString destination = QDir(m_rootPath).filePath(relative);
        if (!pathIsInside(source, stagedRoot)
            || !pathIsInside(
                QFileInfo(destination).absolutePath(), m_rootPath)) {
            if (error) {
                *error = translate("生成文件路径越界。");
            }
            return false;
        }
        QFile sourceFile(source);
        if (!sourceFile.open(QIODevice::ReadOnly)) {
            if (error) {
                *error = sourceFile.errorString();
            }
            return false;
        }
        const QByteArray content = sourceFile.readAll();
        if (QFileInfo::exists(destination)) {
            const QByteArray existingHash = fileSha256(destination);
            const QByteArray nextHash =
                QCryptographicHash::hash(
                    content, QCryptographicHash::Sha256);
            if (existingHash == nextHash) {
                continue;
            }
            QFile existing(destination);
            if (!existing.open(QIODevice::ReadOnly)) {
                if (error) {
                    *error = existing.errorString();
                }
                return false;
            }
            const QString backup =
                QDir(backupRoot).filePath(relative);
            if (!pathIsInside(backup, backupRoot)
                || !writeBytesAtomic(backup, existing.readAll(), error)) {
                return false;
            }
        }
        if (!writeBytesAtomic(destination, content, error)) {
            return false;
        }
        ++applied;
    }

    QJsonObject state = m_activeRunState;
    state.insert(QStringLiteral("status"), QStringLiteral("applied"));
    state.insert(
        QStringLiteral("appliedAt"),
        QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    state.insert(QStringLiteral("appliedFiles"), applied);
    m_activeRunState = state;
    if (!writeRunState(state, error)) {
        return false;
    }
    m_metadata.insert(
        QStringLiteral("updatedAt"),
        QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    writeTextAtomic(
        QDir(m_rootPath).filePath(QStringLiteral(".nebula/novel.json")),
        QString::fromUtf8(
            QJsonDocument(m_metadata).toJson(QJsonDocument::Indented)),
        nullptr);
    return refresh(error);
}

QString Project::absolutePathFor(const QString& relativePath) const
{
    return QDir(m_rootPath).filePath(
        QDir::fromNativeSeparators(relativePath));
}

QString Project::normalizedRelativePath(
    const QString& path,
    bool allowSkillDirectory,
    QString* error) const
{
    QString relative = QDir::fromNativeSeparators(path.trimmed());
    while (relative.startsWith(QStringLiteral("./"))) {
        relative.remove(0, 2);
    }
    if (relative.isEmpty() || QDir::isAbsolutePath(relative)
        || relative.contains(QLatin1Char(':'))
        || relative.startsWith(QStringLiteral("../"))
        || relative.contains(QStringLiteral("/../"))
        || relative.endsWith(QStringLiteral("/.."))) {
        if (error) {
            *error = translate("生成文件路径无效。");
        }
        return QString();
    }
    relative = QDir::cleanPath(relative);
    if (relative == QStringLiteral(".")
        || relative.startsWith(QStringLiteral(".nebula/"))) {
        if (!allowSkillDirectory) {
            if (error) {
                *error = translate(
                    "普通生成文件不能直接写入 .nebula 配置目录。");
            }
            return QString();
        }
        static const QRegularExpression skillPath(
            QStringLiteral(
                "^\\.nebula/skills/[a-z0-9][a-z0-9._-]{1,79}/"
                "(?:manifest\\.json|SKILL\\.md|references/[^\\r\\n]+|"
                "assets/[^\\r\\n]+)$"));
        if (!skillPath.match(relative).hasMatch()) {
            if (error) {
                *error = translate(
                    "只有合法的 Skill 清单、说明和资源可以写入项目 Skill 目录。");
            }
            return QString();
        }
    }
    return relative;
}

bool Project::writeInitialProject(
    const QString& premise,
    const QString& genre,
    const QString& audience,
    const QString& targetLength,
    QString* error)
{
    const QString cleanPremise = premise.trimmed().isEmpty()
        ? QStringLiteral("（在这里记录你的小说想法。）")
        : premise.trimmed();
    const auto write = [this, error](
                           const QString& path,
                           const QString& content) {
        return writeTextAtomic(
            QDir(m_rootPath).filePath(path), content, error);
    };
    const QString header = QStringLiteral(
        "---\n"
        "status: canon\n"
        "---\n\n");
    if (!write(
            QStringLiteral("00_项目/故事圣经.md"),
            header + QStringLiteral("# %1 · 故事圣经\n\n"
                            "## 核心承诺\n\n"
                            "结合[[一句话故事]]、[[主题与卖点]]和[[世界规则]]，"
                            "写清楚读者将持续期待什么。\n\n"
                            "## 不可违背的设定\n\n"
                            "- \n\n"
                            "## 故事主线\n\n"
                            "参见 [[主线]]。\n\n"
                            "## 主要人物\n\n"
                            "参见 [[人物索引]]。\n\n"
                            "## 结局方向\n\n"
                            "- \n")
                         .arg(m_title))) {
        return false;
    }
    if (!write(
            QStringLiteral("00_项目/创作约束.md"),
            header + QStringLiteral(
                         "# 创作约束\n\n"
                         "- 类型：%1\n"
                         "- 目标读者：%2\n"
                         "- 目标篇幅：%3\n"
                         "- 叙事人称：待确定\n"
                         "- 时态：待确定\n"
                         "- 禁忌内容：待确定\n"
                         "- 文风要求：待确定\n")
                         .arg(
                             genre.trimmed().isEmpty()
                                 ? QStringLiteral("待确定")
                                 : genre.trimmed(),
                             audience.trimmed().isEmpty()
                                 ? QStringLiteral("待确定")
                                 : audience.trimmed(),
                             targetLength.trimmed().isEmpty()
                                 ? QStringLiteral("待确定")
                                 : targetLength.trimmed()))) {
        return false;
    }
    if (!write(
            QStringLiteral("00_项目/术语表.md"),
            header + QStringLiteral(
                         "# 术语表\n\n"
                         "只记录统一译名、专有名词和必须一致的称谓。\n\n"
                         "| 术语 | 释义 | 首次出现 | 状态 |\n"
                         "| --- | --- | --- | --- |\n"
                         "|  |  |  | canon |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("01_构思/原始构想.md"),
            header + QStringLiteral("# 原始构想\n\n%1\n").arg(cleanPremise))) {
        return false;
    }
    if (!write(
            QStringLiteral("01_构思/一句话故事.md"),
            header + QStringLiteral(
                         "# 一句话故事\n\n"
                         "当[主角]面对[核心事件]时，TA必须[采取行动]，"
                         "否则[失败代价]。\n\n"
                         "> 从[[原始构想]]提炼，不在本文件推翻原始构想。\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("01_构思/主题与卖点.md"),
            header + QStringLiteral(
                         "# 主题与卖点\n\n"
                         "## 主题问题\n\n- \n\n"
                         "## 类型承诺\n\n- \n\n"
                         "## 差异化卖点\n\n- \n\n"
                         "## 目标情绪\n\n- \n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("01_构思/故事简介.md"),
            header + QStringLiteral(
                         "# 故事简介\n\n"
                         "## 开端\n\n- \n\n"
                         "## 中段升级\n\n- \n\n"
                         "## 高潮\n\n- \n\n"
                         "## 结局\n\n- \n\n"
                         "关联：[[故事圣经]]、[[主线]]、[[人物索引]]。\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("02_人物/人物索引.md"),
            header + QStringLiteral(
                         "# 人物索引\n\n"
                         "| 人物 | 故事角色 | 当前状态 | 首次出现 |\n"
                         "| --- | --- | --- | --- |\n"
                         "|  |  | draft |  |\n\n"
                         "人物关系见 [[人物关系]]，角色变化见 [[角色弧光]]。\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("02_人物/人物关系.md"),
            header + QStringLiteral(
                         "# 人物关系\n\n"
                         "| 来源 | 关系 | 目标 | 生效范围 | 状态 |\n"
                         "| --- | --- | --- | --- | --- |\n"
                         "|  |  |  |  | draft |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("02_人物/角色弧光.md"),
            header + QStringLiteral(
                         "# 角色弧光\n\n"
                         "## 主角\n\n"
                         "| 阶段 | 外在目标 | 内在需求 | 缺陷 | 关键选择 |\n"
                         "| --- | --- | --- | --- | --- |\n"
                         "| 开篇 |  |  |  |  |\n"
                         "| 中段 |  |  |  |  |\n"
                         "| 结局 |  |  |  |  |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("03_世界/世界规则.md"),
            header + QStringLiteral(
                         "# 世界规则\n\n"
                         "## 基本现实\n\n- \n\n"
                         "## 能力与限制\n\n- \n\n"
                         "## 社会与权力\n\n- \n\n"
                         "## 不可破坏的规则\n\n- \n\n"
                         "关联 [[地点索引]]、[[组织索引]]、[[故事圣经]]。\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("03_世界/地点/地点索引.md"),
            header + QStringLiteral(
                         "# 地点索引\n\n"
                         "| 地点 | 功能 | 出现章节 | 状态 |\n"
                         "| --- | --- | --- | --- |\n"
                         "|  |  |  | draft |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("03_世界/组织/组织索引.md"),
            header + QStringLiteral(
                         "# 组织索引\n\n"
                         "| 组织 | 目标 | 关键人物 | 状态 |\n"
                         "| --- | --- | --- | --- |\n"
                         "|  |  |  | draft |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("04_情节/主线.md"),
            header + QStringLiteral(
                         "# 主线\n\n"
                         "## 起始状态\n\n- \n\n"
                         "## 激励事件\n\n- \n\n"
                         "## 冲突升级\n\n- \n\n"
                         "## 最低谷\n\n- \n\n"
                         "## 高潮与结局\n\n- \n\n"
                         "关联 [[支线索引]]、[[伏笔与回收]]、[[时间线]]。\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("04_情节/支线/支线索引.md"),
            header + QStringLiteral(
                         "# 支线索引\n\n"
                         "| 支线 | 关联人物 | 服务主线 | 开始 | 回收 | 状态 |\n"
                         "| --- | --- | --- | --- | --- | --- |\n"
                         "|  |  |  |  |  | draft |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("04_情节/伏笔与回收.md"),
            header + QStringLiteral(
                         "# 伏笔与回收\n\n"
                         "| ID | 伏笔 | 埋设位置 | 回收位置 | 状态 |\n"
                         "| --- | --- | --- | --- | --- |\n"
                         "| F001 |  |  |  | planned |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("04_情节/时间线.md"),
            header + QStringLiteral(
                         "# 时间线\n\n"
                         "| 故事时间 | 叙事位置 | 事件 | 涉及人物 | 因果前驱 |\n"
                         "| --- | --- | --- | --- | --- |\n"
                         "|  |  |  |  |  |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("04_情节/角色状态.md"),
            header + QStringLiteral(
                         "# 角色状态\n\n"
                         "| 章节 | 人物 | 所在地 | 目标 | 已知信息 | 物品/伤势 |\n"
                         "| --- | --- | --- | --- | --- | --- |\n"
                         "|  |  |  |  |  |  |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("05_大纲/分卷大纲/分卷索引.md"),
            header + QStringLiteral(
                         "# 分卷索引\n\n"
                         "| 分卷 | 核心冲突 | 开始状态 | 结束状态 | 状态 |\n"
                         "| --- | --- | --- | --- | --- |\n"
                         "| 第一卷 |  |  |  | draft |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("05_大纲/章节大纲/章节索引.md"),
            header + QStringLiteral(
                         "# 章节索引\n\n"
                         "| 章节 | 目标 | 冲突 | 转折 | 伏笔 | 状态 |\n"
                         "| --- | --- | --- | --- | --- | --- |\n"
                         "| 001 |  |  |  |  | planned |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("06_正文/第一卷/第一卷索引.md"),
            header + QStringLiteral(
                         "# 第一卷正文\n\n"
                         "正文文件按章节拆分，并链接到对应章节大纲。\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("07_审校/连续性问题.md"),
            header + QStringLiteral(
                         "# 连续性问题\n\n"
                         "| 等级 | 问题 | 证据 | 建议 | 状态 |\n"
                         "| --- | --- | --- | --- | --- |\n"
                         "|  |  |  |  | open |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("07_审校/节奏问题.md"),
            header + QStringLiteral(
                         "# 节奏问题\n\n"
                         "| 范围 | 问题 | 读者影响 | 建议 | 状态 |\n"
                         "| --- | --- | --- | --- | --- |\n"
                         "|  |  |  |  | open |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("07_审校/修改记录.md"),
            header + QStringLiteral(
                         "# 修改记录\n\n"
                         "| 日期 | 范围 | 修改原因 | 关联运行 |\n"
                         "| --- | --- | --- | --- |\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("08_素材/灵感.md"),
            header + QStringLiteral("# 灵感\n\n"))) {
        return false;
    }
    if (!write(
            QStringLiteral("08_素材/参考.md"),
            header + QStringLiteral(
                         "# 参考\n\n"
                         "只记录创作参考资料和需要转化为原创设定的思路。\n"))) {
        return false;
    }

    QJsonObject manifest;
    manifest.insert(QStringLiteral("schemaVersion"), 1);
    manifest.insert(QStringLiteral("id"), QStringLiteral("novel-project"));
    manifest.insert(
        QStringLiteral("name"),
        QStringLiteral("%1 · 小说项目工作流").arg(m_title));
    manifest.insert(QStringLiteral("version"), QStringLiteral("1.0.0"));
    manifest.insert(
        QStringLiteral("description"),
        QStringLiteral("当前小说项目的创作流程、设定一致性规则和写回边界。"));
    QJsonObject publisher;
    publisher.insert(QStringLiteral("id"), QStringLiteral("nebula"));
    publisher.insert(QStringLiteral("name"), QStringLiteral("Nebula"));
    manifest.insert(QStringLiteral("publisher"), publisher);
    manifest.insert(
        QStringLiteral("minEditorVersion"),
        QStringLiteral("1.9.0"));
    manifest.insert(
        QStringLiteral("permissions"),
        QJsonArray{
            QStringLiteral("document.read"),
            QStringLiteral("document.write")});
    manifest.insert(
        QStringLiteral("files"),
        QJsonArray{
            QStringLiteral("manifest.json"),
            QStringLiteral("SKILL.md")});
    if (!write(
            QStringLiteral(".nebula/skills/novel-project/manifest.json"),
            QString::fromUtf8(
                QJsonDocument(manifest).toJson(QJsonDocument::Indented)))) {
        return false;
    }
    return write(
        QStringLiteral(".nebula/skills/novel-project/SKILL.md"),
        projectSkillInstructions(m_title, cleanPremise));
}

bool Project::writeRunState(
    const QJsonObject& state,
    QString* error) const
{
    if (m_activeRunId.isEmpty()) {
        if (error) {
            *error = translate("当前没有小说运行。");
        }
        return false;
    }
    return writeTextAtomic(
        QDir(m_rootPath)
            .filePath(QStringLiteral(".nebula/runs/%1/run.json")
                          .arg(m_activeRunId)),
        QString::fromUtf8(
            QJsonDocument(state).toJson(QJsonDocument::Indented)),
        error);
}

QJsonObject Project::loadRunState(QString* error) const
{
    if (error) {
        error->clear();
    }
    if (m_activeRunId.isEmpty()) {
        return QJsonObject();
    }
    QFile file(
        QDir(activeRunDirectory()).filePath(QStringLiteral("run.json")));
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return QJsonObject();
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

QVector<Project::LinkReference> Project::parseLinks(
    const QString& markdown) const
{
    QVector<LinkReference> references;
    static const QRegularExpression wikiLink(
        QStringLiteral("\\[\\[([^\\]\\r\\n]+)\\]\\]"));
    static const QRegularExpression markdownLink(
        QStringLiteral(
            "(?<!!)\\[([^\\]\\r\\n]*)\\]"
            "\\(\\s*(<[^>\\r\\n]+>|[^)\\s]+)"
            "(?:\\s+(?:\"[^\"\\r\\n]*\"|'[^'\\r\\n]*'))?\\s*\\)"));
    const QStringList lines = markdown.split(
        QRegularExpression(QStringLiteral("\\r?\\n")));
    bool insideFence = false;
    QChar fenceCharacter;
    for (int index = 0; index < lines.size(); ++index) {
        const QString line = lines.at(index);
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QStringLiteral("```"))
            || trimmed.startsWith(QStringLiteral("~~~"))) {
            const QChar marker = trimmed.at(0);
            if (!insideFence) {
                insideFence = true;
                fenceCharacter = marker;
            } else if (marker == fenceCharacter) {
                insideFence = false;
            }
            continue;
        }
        if (insideFence) {
            continue;
        }
        QString searchable = line;
        int codeStart = 0;
        while ((codeStart = searchable.indexOf(QLatin1Char('`'), codeStart))
               >= 0) {
            const int codeEnd = searchable.indexOf(QLatin1Char('`'), codeStart + 1);
            if (codeEnd < 0) {
                break;
            }
            for (int position = codeStart; position <= codeEnd; ++position) {
                searchable[position] = QLatin1Char(' ');
            }
            codeStart = codeEnd + 1;
        }

        auto wikiMatches = wikiLink.globalMatch(searchable);
        while (wikiMatches.hasNext()) {
            const QRegularExpressionMatch match = wikiMatches.next();
            const QString body = match.captured(1);
            const QStringList parts = body.split(QLatin1Char('|'));
            LinkReference reference;
            reference.target = parts.value(0).trimmed();
            reference.label = parts.size() > 1
                ? parts.mid(1).join(QLatin1Char('|')).trimmed()
                : reference.target;
            const int fragment = reference.target.indexOf(QLatin1Char('#'));
            if (fragment >= 0) {
                reference.fragment =
                    reference.target.mid(fragment + 1).trimmed();
                reference.target = reference.target.left(fragment).trimmed();
            }
            reference.line = index + 1;
            if (!reference.target.isEmpty()) {
                references.append(reference);
            }
        }

        auto markdownMatches = markdownLink.globalMatch(searchable);
        while (markdownMatches.hasNext()) {
            const QRegularExpressionMatch match = markdownMatches.next();
            QString target = match.captured(2).trimmed();
            if (target.startsWith(QLatin1Char('<'))
                && target.endsWith(QLatin1Char('>'))) {
                target = target.mid(1, target.size() - 2);
            }
            if (target.startsWith(QStringLiteral("http:"))
                || target.startsWith(QStringLiteral("https:"))
                || target.startsWith(QStringLiteral("mailto:"))
                || target.startsWith(QStringLiteral("#"))) {
                continue;
            }
            LinkReference reference;
            reference.target = QUrl::fromPercentEncoding(target.toUtf8());
            reference.label = match.captured(1).trimmed();
            const int fragment = reference.target.indexOf(QLatin1Char('#'));
            if (fragment >= 0) {
                reference.fragment =
                    reference.target.mid(fragment + 1).trimmed();
                reference.target =
                    reference.target.left(fragment).trimmed();
            }
            reference.line = index + 1;
            if (!reference.target.isEmpty()) {
                references.append(reference);
            }
        }
    }
    return references;
}

QString Project::resolveLink(
    const QString& sourcePath,
    const QString& target) const
{
    QString clean = QDir::fromNativeSeparators(target.trimmed());
    if (clean.isEmpty()) {
        return QString();
    }
    if (clean.contains(QLatin1Char('/'))
        || clean.contains(QLatin1Char('\\'))) {
        const QString relative = QDir::cleanPath(
            QFileInfo(sourcePath).dir().filePath(clean));
        for (const Note& note : m_notes) {
            if (aliasKey(note.path) == aliasKey(relative)) {
                return note.path;
            }
            if (QFileInfo(relative).suffix().isEmpty()
                && aliasKey(note.path)
                    == aliasKey(relative + QStringLiteral(".md"))) {
                return note.path;
            }
        }
    }
    const QString key = aliasKey(clean);
    for (const Note& note : m_notes) {
        if (aliasKey(note.title) == key
            || aliasKey(QFileInfo(note.path).completeBaseName()) == key
            || aliasKey(note.path) == key) {
            return note.path;
        }
        for (const QString& alias : note.aliases) {
            if (aliasKey(alias) == key) {
                return note.path;
            }
        }
    }
    return QString();
}

} // namespace Nebula::Novel
