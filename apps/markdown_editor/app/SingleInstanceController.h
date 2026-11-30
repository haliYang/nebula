#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QLocalServer;
class QLocalSocket;
class QLockFile;

class SingleInstanceController final : public QObject
{
    Q_OBJECT

public:
    enum class StartResult {
        Primary,
        Forwarded,
        Failed
    };

    explicit SingleInstanceController(QObject* parent = nullptr);
    ~SingleInstanceController() override;

    StartResult start(const QStringList& filePaths);
    StartResult start(
        const QString& serverName,
        const QString& lockFilePath,
        const QStringList& filePaths);

    static QString defaultServerName();
    static QString defaultLockFilePath();
    static bool forwardToRunningInstance(
        const QString& serverName,
        const QStringList& filePaths);

signals:
    void filesReceived(const QStringList& filePaths);

private:
    void acceptConnections();
    void readClient(QLocalSocket* socket);
    void releaseResources();

    QLockFile* m_lockFile = nullptr;
    QLocalServer* m_server = nullptr;
    QString m_serverName;
    bool m_started = false;
};
