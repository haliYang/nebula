#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

class ExtensionBridge final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString documentUrl READ documentUrl CONSTANT)
    Q_PROPERTY(QString documentName READ documentName CONSTANT)
    Q_PROPERTY(qint64 documentSize READ documentSize CONSTANT)
    Q_PROPERTY(QString commandId READ commandId CONSTANT)
    Q_PROPERTY(int documentAnchorPosition READ documentAnchorPosition CONSTANT)
    Q_PROPERTY(int documentSelectionStart READ documentSelectionStart CONSTANT)
    Q_PROPERTY(int documentSelectionEnd READ documentSelectionEnd CONSTANT)

public:
    ExtensionBridge(
        QStringList permissions,
        QObject* parent = nullptr);

    void setDocument(
        const QString& url,
        const QString& name,
        const QString& localPath = QString());
    void setStorageDirectory(const QString& path);
    void setCommandContext(
        const QString& commandId,
        int anchorPosition,
        int selectionStart,
        int selectionEnd);
    QString documentUrl() const;
    QString documentName() const;
    qint64 documentSize() const;
    QString commandId() const;
    int documentAnchorPosition() const;
    int documentSelectionStart() const;
    int documentSelectionEnd() const;

public slots:
    void saveFile(
        const QString& suggestedName,
        const QString& mimeType,
        const QString& base64Data);
    void copyText(const QString& text);
    void insertMarkdown(const QString& markdown);
    void setTitle(const QString& title);
    void requestDocumentChunk(
        const QString& requestId,
        qint64 offset,
        int length);
    void writeStorage(
        const QString& fileName,
        const QString& base64Data);
    void readStorage(
        const QString& requestId,
        const QString& fileName);
    void removeStorage(const QString& fileName);
    void replaceDocumentRange(
        int start,
        int end,
        const QString& expectedSha256,
        const QString& replacement);
    void requestGitOperation(
        const QString& requestId,
        const QString& operation,
        const QString& argumentsJson);

signals:
    void saveFileRequested(
        const QString& suggestedName,
        const QString& mimeType,
        const QByteArray& data);
    void markdownInsertionRequested(const QString& markdown);
    void titleChangeRequested(const QString& title);
    void statusMessage(const QString& message);
    void documentChunkReady(
        const QString& requestId,
        const QString& base64Data,
        bool last,
        const QString& error);
    void storageReadFinished(
        const QString& requestId,
        const QString& base64Data,
        const QString& error);
    void storageChanged(
        const QString& fileName,
        bool success,
        const QString& error);
    void documentReplacementRequested(
        int start,
        int end,
        const QString& expectedSha256,
        const QString& replacement);
    void gitOperationFinished(
        const QString& requestId,
        const QString& resultJson,
        const QString& error);

private:
    bool allowed(const QString& permission) const;
    void reject(const QString& permission);
    void finishGitOperation(
        const QString& requestId,
        const QString& operation,
        const QString& repository,
        const QString& relativePath,
        const QJsonObject& arguments);
    void runGit(
        const QString& requestId,
        const QString& repository,
        const QStringList& arguments,
        int timeoutMs = 12000);

    QStringList m_permissions;
    QString m_documentUrl;
    QString m_documentName;
    QString m_documentLocalPath;
    qint64 m_documentSize = 0;
    QString m_storageDirectory;
    QString m_commandId;
    int m_documentAnchorPosition = -1;
    int m_documentSelectionStart = -1;
    int m_documentSelectionEnd = -1;
};
