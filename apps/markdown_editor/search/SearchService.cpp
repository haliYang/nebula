#include "SearchService.h"

#include "../document/DocumentTypes.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QTextStream>

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#endif

namespace {

constexpr qint64 kMaximumContentFileBytes = 8 * 1024 * 1024;
constexpr int kMaximumPreviewCharacters = 180;

bool isCancelled(
    const std::shared_ptr<std::atomic_bool>& cancelled)
{
    return cancelled
        && cancelled->load(std::memory_order_relaxed);
}

class SearchMatcher final
{
public:
    explicit SearchMatcher(const DocumentSearchRequest& request)
        : m_query(request.query)
        , m_caseSensitivity(
              request.caseSensitive
                  ? Qt::CaseSensitive
                  : Qt::CaseInsensitive)
        , m_literal(!request.useRegex && !request.wholeWord)
    {
        if (!m_literal) {
            m_pattern =
                DocumentSearchService::buildPattern(request, &m_error);
        }
    }

    bool isValid() const
    {
        return m_literal || m_pattern.isValid();
    }

    QString errorString() const
    {
        return m_error;
    }

    bool find(
        const QString& text,
        int from,
        int* start,
        int* length) const
    {
        if (start) {
            *start = -1;
        }
        if (length) {
            *length = 0;
        }
        if (m_literal) {
            const int index = text.indexOf(
                m_query, from, m_caseSensitivity);
            if (index < 0) {
                return false;
            }
            if (start) {
                *start = index;
            }
            if (length) {
                *length = m_query.size();
            }
            return true;
        }

        const QRegularExpressionMatch match =
            m_pattern.match(text, from);
        if (!match.hasMatch()) {
            return false;
        }
        if (start) {
            *start = match.capturedStart();
        }
        if (length) {
            *length = match.capturedLength();
        }
        return true;
    }

private:
    QString m_query;
    Qt::CaseSensitivity m_caseSensitivity;
    bool m_literal = false;
    QRegularExpression m_pattern;
    QString m_error;
};

QString normalizedRelativePath(QString path)
{
    path = QDir::fromNativeSeparators(path);
    while (path.startsWith(QStringLiteral("./"))) {
        path.remove(0, 2);
    }
    while (path.startsWith(QLatin1Char('/'))) {
        path.remove(0, 1);
    }
    while (path.contains(QStringLiteral("//"))) {
        path.replace(QStringLiteral("//"), QStringLiteral("/"));
    }
    return path;
}

QStringList splitPatterns(const QString& input)
{
    QString normalized = input;
    normalized.replace(QChar(0xFF0C), QLatin1Char(','));
    normalized.replace(QChar(0xFF1B), QLatin1Char(';'));
    const QStringList values = normalized.split(
        QRegularExpression(QStringLiteral("[,;\\r\\n]+")),
        Qt::SkipEmptyParts);
    QStringList result;
    for (QString value : values) {
        value = normalizedRelativePath(value.trimmed());
        if (value.size() >= 2
            && ((value.startsWith(QLatin1Char('"'))
                 && value.endsWith(QLatin1Char('"')))
                || (value.startsWith(QLatin1Char('\''))
                    && value.endsWith(QLatin1Char('\''))))) {
            value = value.mid(1, value.size() - 2).trimmed();
        }
        while (value.endsWith(QLatin1Char('/'))) {
            value.chop(1);
        }
        if (!value.isEmpty()) {
            result.append(value);
        }
    }
    return result;
}

QString globToRegularExpression(const QString& pattern)
{
    QString expression = QStringLiteral("^");
    for (int index = 0; index < pattern.size(); ++index) {
        const QChar character = pattern.at(index);
        if (character == QLatin1Char('*')) {
            if (index + 1 < pattern.size()
                && pattern.at(index + 1) == QLatin1Char('*')) {
                ++index;
                if (index + 1 < pattern.size()
                    && pattern.at(index + 1) == QLatin1Char('/')) {
                    ++index;
                    expression += QStringLiteral("(?:.*/)?");
                } else {
                    expression += QStringLiteral(".*");
                }
            } else {
                expression += QStringLiteral("[^/]*");
            }
        } else if (character == QLatin1Char('?')) {
            expression += QStringLiteral("[^/]");
        } else {
            expression += QRegularExpression::escape(
                QString(character));
        }
    }
    expression += QLatin1Char('$');
    return expression;
}

struct CompiledFilterPattern {
    QString pattern;
    bool hasSlash = false;
    bool hasWildcard = false;
    QRegularExpression expression;

    bool matches(
        const QString& relativePath,
        const QString& fileName,
        bool directory) const
    {
        if (pattern.isEmpty()) {
            return false;
        }

        QString normalizedPath =
            normalizedRelativePath(relativePath);
        if (directory
            && !normalizedPath.endsWith(QLatin1Char('/'))) {
            normalizedPath += QLatin1Char('/');
        }

        constexpr Qt::CaseSensitivity sensitivity =
            Qt::CaseInsensitive;

        if (!hasWildcard) {
            QString candidate = normalizedPath;
            if (candidate.endsWith(QLatin1Char('/'))) {
                candidate.chop(1);
            }
            if (!hasSlash) {
                const QStringList segments = candidate.split(
                    QLatin1Char('/'), Qt::SkipEmptyParts);
                for (const QString& segment : segments) {
                    if (segment.compare(
                            pattern, sensitivity) == 0) {
                        return true;
                    }
                }
                return false;
            }
            return candidate.compare(pattern, sensitivity) == 0
                || candidate.startsWith(
                       pattern + QLatin1Char('/'),
                       sensitivity);
        }

        if (!expression.isValid()) {
            return false;
        }
        if (!hasSlash) {
            QString candidate = normalizedPath;
            if (candidate.endsWith(QLatin1Char('/'))) {
                candidate.chop(1);
            }
            const QStringList segments = candidate.split(
                QLatin1Char('/'), Qt::SkipEmptyParts);
            for (const QString& segment : segments) {
                if (expression.match(segment).hasMatch()) {
                    return true;
                }
            }
            return expression.match(fileName).hasMatch();
        }
        if (expression.match(normalizedPath).hasMatch()) {
            return true;
        }
        if (normalizedPath.endsWith(QLatin1Char('/'))) {
            QString withoutSlash = normalizedPath;
            withoutSlash.chop(1);
            return expression.match(withoutSlash).hasMatch();
        }
        return false;
    }
};

QVector<CompiledFilterPattern> compileFilterPatterns(
    const QString& input)
{
    QVector<CompiledFilterPattern> compiled;
    for (const QString& value : splitPatterns(input)) {
        CompiledFilterPattern pattern;
        pattern.pattern = normalizedRelativePath(value);
        if (pattern.pattern.isEmpty()) {
            continue;
        }
        pattern.hasSlash =
            pattern.pattern.contains(QLatin1Char('/'));
        pattern.hasWildcard =
            pattern.pattern.contains(QLatin1Char('*'))
            || pattern.pattern.contains(QLatin1Char('?'));
        if (pattern.hasWildcard) {
            pattern.expression = QRegularExpression(
                globToRegularExpression(pattern.pattern),
                QRegularExpression::CaseInsensitiveOption);
            if (!pattern.expression.isValid()) {
                continue;
            }
        }
        compiled.append(pattern);
    }
    return compiled;
}

bool matchesAnyPattern(
    const QVector<CompiledFilterPattern>& patterns,
    const QString& relativePath,
    const QString& fileName,
    bool directory)
{
    for (const CompiledFilterPattern& pattern : patterns) {
        if (pattern.matches(relativePath, fileName, directory)) {
            return true;
        }
    }
    return false;
}

bool matchesCompiledFilters(
    const QVector<CompiledFilterPattern>& includes,
    const QVector<CompiledFilterPattern>& excludes,
    const QString& relativePath,
    const QString& fileName,
    bool directory)
{
    if (!includes.isEmpty()
        && !matchesAnyPattern(
               includes, relativePath, fileName, directory)) {
        return false;
    }
    return !matchesAnyPattern(
        excludes, relativePath, fileName, directory);
}

bool isSearchableContentSuffix(const QString& suffix)
{
    static const QStringList suffixes = {
        QStringLiteral("md"),
        QStringLiteral("markdown"),
        QStringLiteral("mdown"),
        QStringLiteral("html"),
        QStringLiteral("htm"),
        QStringLiteral("txt"),
        QStringLiteral("text"),
        QStringLiteral("json"),
        QStringLiteral("xml")
    };
    return suffixes.contains(suffix);
}

void setHighlight(
    DocumentSearchResult* result,
    int start,
    int length)
{
    result->highlightStart = start;
    result->highlightLength = length;
}

void buildContentPreview(
    const QString& line,
    int matchStartInLine,
    int matchLengthInLine,
    DocumentSearchResult* result)
{
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) {
        result->preview.clear();
        return;
    }

    int leadingWhitespace = 0;
    while (leadingWhitespace < line.size()
           && line.at(leadingWhitespace).isSpace()) {
        ++leadingWhitespace;
    }
    const int matchStart = qMax(
        0, matchStartInLine - leadingWhitespace);
    const int matchLength = qMax(0, matchLengthInLine);

    int windowStart = 0;
    if (trimmed.size() > kMaximumPreviewCharacters) {
        windowStart = qBound(
            0,
            matchStart - 48,
            trimmed.size() - kMaximumPreviewCharacters);
    }
    const int windowEnd = qMin(
        trimmed.size(),
        windowStart + kMaximumPreviewCharacters);
    QString preview = trimmed.mid(
        windowStart, windowEnd - windowStart);
    const bool prefixEllipsis = windowStart > 0;
    const bool suffixEllipsis = windowEnd < trimmed.size();
    if (prefixEllipsis) {
        preview.prepend(QChar(0x2026));
    }
    if (suffixEllipsis) {
        preview.append(QChar(0x2026));
    }

    const int highlightStart =
        matchStart - windowStart + (prefixEllipsis ? 1 : 0);
    const int highlightLength = qBound(
        0,
        matchLength,
        qMax(0, preview.size() - highlightStart));
    result->preview = preview;
    setHighlight(result, highlightStart, highlightLength);
}

bool appendResult(
    const DocumentSearchResult& result,
    const DocumentSearchRequest& request,
    DocumentSearchResponse* response)
{
    if (response->results.size() >= request.maxResults) {
        response->truncated = true;
        return false;
    }
    response->results.append(result);
    return true;
}

QString directoryLabelFor(
    const QString& rootName,
    const QString& relativePath)
{
    const int separator = relativePath.lastIndexOf(QLatin1Char('/'));
    const QString parent = separator > 0
        ? relativePath.left(separator) : QString();
    if (rootName.isEmpty()) {
        return parent;
    }
    return parent.isEmpty()
        ? rootName
        : rootName + QLatin1Char('/') + parent;
}

void searchFileContent(
    const DocumentSearchResult& base,
    const SearchMatcher& matcher,
    const DocumentSearchRequest& request,
    const std::shared_ptr<std::atomic_bool>& cancelled,
    DocumentSearchResponse* response)
{
    QFile file(base.filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    if (file.size() > kMaximumContentFileBytes) {
        return;
    }
    if (file.peek(8192).contains('\0')) {
        return;
    }

    QTextStream stream(&file);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    stream.setCodec("UTF-8");
#else
    stream.setEncoding(QStringConverter::Utf8);
#endif
    int lineNumber = 1;
    while (!stream.atEnd()) {
        if (isCancelled(cancelled)) {
            response->cancelled = true;
            return;
        }
        QString line = stream.readLine();
        if (lineNumber == 1 && !line.isEmpty()
            && line.front() == QChar(0xFEFF)) {
            line.remove(0, 1);
        }
        int matchStart = -1;
        int matchLength = 0;
        if (matcher.find(line, 0, &matchStart, &matchLength)) {
            DocumentSearchResult result = base;
            result.line = lineNumber;
            result.column = qMax(0, matchStart);
            result.matchLength = qMax(0, matchLength);
            buildContentPreview(
                line, matchStart, matchLength, &result);
            if (!appendResult(result, request, response)) {
                return;
            }
        }
        ++lineNumber;
    }
}

void scanRoot(
    const QString& rootPath,
    const QString& rootName,
    const QString& relativeDirectory,
    const DocumentSearchRequest& request,
    const SearchMatcher& matcher,
    const QVector<CompiledFilterPattern>& includes,
    const QVector<CompiledFilterPattern>& excludes,
    const std::shared_ptr<std::atomic_bool>& cancelled,
    DocumentSearchResponse* response)
{
    if (isCancelled(cancelled)) {
        response->cancelled = true;
        return;
    }
    if (response->truncated) {
        return;
    }

    const QDir directory = relativeDirectory.isEmpty()
        ? QDir(rootPath)
        : QDir(QDir(rootPath).filePath(relativeDirectory));
    const QFileInfoList entries = directory.entryInfoList(
        QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot
            | QDir::NoSymLinks,
        QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo& entry : entries) {
        if (isCancelled(cancelled)) {
            response->cancelled = true;
            return;
        }
        if (response->truncated) {
            return;
        }
        if (entry.isHidden()) {
            continue;
        }

        const QString relativePath = relativeDirectory.isEmpty()
            ? entry.fileName()
            : relativeDirectory + QLatin1Char('/') + entry.fileName();

        if (entry.isDir()) {
            if (matchesAnyPattern(
                    excludes,
                    relativePath,
                    entry.fileName(),
                    true)) {
                continue;
            }
            scanRoot(
                rootPath,
                rootName,
                relativePath,
                request,
                matcher,
                includes,
                excludes,
                cancelled,
                response);
            continue;
        }
        if (!entry.isFile()) {
            continue;
        }

        const QString suffix = entry.suffix().toLower();
        if (request.mode == DocumentSearchMode::Content) {
            if (!isSearchableContentSuffix(suffix)) {
                continue;
            }
        } else if (!DocumentTypes::isSupportedExtension(
                       entry.fileName())) {
            continue;
        }
        if (!matchesCompiledFilters(
                includes,
                excludes,
                relativePath,
                entry.fileName(),
                false)) {
            continue;
        }

        ++response->scannedFiles;
        DocumentSearchResult result;
        result.filePath = entry.absoluteFilePath();
        result.rootPath = rootPath;
        result.fileName = entry.fileName();
        result.directoryLabel =
            directoryLabelFor(rootName, relativePath);

        if (request.mode == DocumentSearchMode::Files) {
            int matchStart = -1;
            int matchLength = 0;
            const bool matchesName = matcher.find(
                result.fileName, 0, &matchStart, &matchLength);
            const bool matchesPath = matchesName
                || matcher.find(
                    relativePath, 0, &matchStart, &matchLength);
            if (!matchesPath) {
                continue;
            }
            const QString fullLabel = rootName.isEmpty()
                ? relativePath
                : rootName + QLatin1Char('/') + relativePath;
            result.preview = fullLabel;
            if (matcher.find(
                    fullLabel, 0, &matchStart, &matchLength)) {
                setHighlight(&result, matchStart, matchLength);
            }
            if (!appendResult(result, request, response)) {
                return;
            }
            continue;
        }

        searchFileContent(
            result, matcher, request, cancelled, response);
    }
}

} // namespace

DocumentSearchResponse DocumentSearchService::search(
    const DocumentSearchRequest& input,
    const std::shared_ptr<std::atomic_bool>& cancelled)
{
    DocumentSearchRequest request = input;
    request.roots.removeDuplicates();
    request.maxResults = qMax(1, request.maxResults);

    DocumentSearchResponse response;
    if (isCancelled(cancelled)) {
        response.cancelled = true;
        return response;
    }

    if (request.query.isEmpty()) {
        return response;
    }

    const SearchMatcher matcher(request);
    if (!matcher.isValid()) {
        response.error = matcher.errorString();
        return response;
    }

    const QVector<CompiledFilterPattern> includes =
        compileFilterPatterns(request.includePatterns);
    const QVector<CompiledFilterPattern> excludes =
        compileFilterPatterns(request.excludePatterns);

    for (const QString& rawRoot : request.roots) {
        if (isCancelled(cancelled)) {
            response.cancelled = true;
            break;
        }
        const QFileInfo rootInfo(rawRoot);
        if (!rootInfo.exists() || !rootInfo.isDir()) {
            continue;
        }
        const QString rootPath = rootInfo.canonicalFilePath().isEmpty()
            ? rootInfo.absoluteFilePath()
            : rootInfo.canonicalFilePath();
        const QString rootName =
            rootInfo.fileName().isEmpty()
                ? QDir(rootPath).dirName()
                : rootInfo.fileName();
        scanRoot(
            rootPath,
            rootName,
            QString(),
            request,
            matcher,
            includes,
            excludes,
            cancelled,
            &response);
        if (response.truncated || response.cancelled) {
            break;
        }
    }
    return response;
}

QRegularExpression DocumentSearchService::buildPattern(
    const DocumentSearchRequest& request,
    QString* error)
{
    if (error) {
        error->clear();
    }
    if (request.query.isEmpty()) {
        return QRegularExpression();
    }

    QString expression = request.useRegex
        ? request.query
        : QRegularExpression::escape(request.query);
    if (request.wholeWord) {
        expression = QStringLiteral("\\b(?:%1)\\b").arg(expression);
    }
    QRegularExpression::PatternOptions options =
        QRegularExpression::UseUnicodePropertiesOption;
    if (!request.caseSensitive) {
        options |= QRegularExpression::CaseInsensitiveOption;
    }
    QRegularExpression pattern(expression, options);
    if (!pattern.isValid() && error) {
        *error = pattern.errorString();
    }
    return pattern;
}

bool DocumentSearchService::matchesFilters(
    const QString& relativePath,
    const QString& fileName,
    const QString& includePatterns,
    const QString& excludePatterns,
    bool directory)
{
    return matchesCompiledFilters(
        compileFilterPatterns(includePatterns),
        compileFilterPatterns(excludePatterns),
        relativePath,
        fileName,
        directory);
}