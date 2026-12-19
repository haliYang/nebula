#pragma once

#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QVector>

#include <atomic>
#include <memory>

enum class DocumentSearchMode {
    Content,
    Files
};

struct DocumentSearchRequest {
    QStringList roots;
    QString query;
    QString includePatterns;
    QString excludePatterns;
    DocumentSearchMode mode = DocumentSearchMode::Content;
    bool caseSensitive = false;
    bool wholeWord = false;
    bool useRegex = false;
    int maxResults = 500;
};

struct DocumentSearchResult {
    QString filePath;
    QString rootPath;
    QString fileName;
    QString directoryLabel;
    int line = 0;
    int column = 0;
    int matchLength = 0;
    QString preview;
    int highlightStart = -1;
    int highlightLength = 0;
};

struct DocumentSearchResponse {
    QVector<DocumentSearchResult> results;
    QString error;
    int scannedFiles = 0;
    bool truncated = false;
    bool cancelled = false;
};

class DocumentSearchService final
{
public:
    static DocumentSearchResponse search(
        const DocumentSearchRequest& request,
        const std::shared_ptr<std::atomic_bool>& cancelled = nullptr);

    static QRegularExpression buildPattern(
        const DocumentSearchRequest& request,
        QString* error = nullptr);

    static bool matchesFilters(
        const QString& relativePath,
        const QString& fileName,
        const QString& includePatterns,
        const QString& excludePatterns,
        bool directory = false);
};