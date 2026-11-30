#pragma once

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Nebula::Mcp {

enum class ConnectionState {
    Stopped,
    Starting,
    Connected,
    Error
};

enum class ToolPermission {
    Ask,
    Allow,
    Deny
};

struct ServerDefinition
{
    QString id;
    QString name;
    QString command;
    QStringList arguments;
    QString workingDirectory;
    QHash<QString, QString> environment;
    QHash<QString, ToolPermission> toolPermissions;
    bool enabled = true;
};

struct ToolDefinition
{
    QString serverId;
    QString name;
    QString title;
    QString description;
    QJsonObject inputSchema;
    bool readOnly = false;
};

struct ToolCallResult
{
    bool success = false;
    QJsonObject result;
    QString error;
};

/**
 * @brief MCP stdio client and persistent server registry.
 *
 * Servers are never started automatically. connectServer() is an explicit
 * user action, and only manually requested tool calls are sent to the process.
 */
class Runtime final : public QObject
{
    Q_OBJECT

public:
    explicit Runtime(QString configurationFile, QObject* parent = nullptr);
    ~Runtime() override;

    bool load(QString* error = nullptr);
    bool save(QString* error = nullptr) const;

    const QVector<ServerDefinition>& servers() const;
    const ServerDefinition* find(const QString& id) const;

    bool upsertServer(
        const ServerDefinition& server,
        QString* error = nullptr);
    bool removeServer(
        const QString& id,
        QString* error = nullptr);
    bool setEnabled(
        const QString& id, bool enabled,
        QString* error = nullptr);
    ToolPermission toolPermission(
        const QString& serverId,
        const QString& toolName) const;
    bool setToolPermission(
        const QString& serverId,
        const QString& toolName,
        ToolPermission permission,
        QString* error = nullptr);

    bool connectServer(
        const QString& id, QString* error = nullptr);
    void disconnectServer(const QString& id);
    ConnectionState connectionState(const QString& id) const;
    QString connectionError(const QString& id) const;
    bool isConnected(const QString& id) const;

    QVector<ToolDefinition> tools(const QString& serverId) const;
    QString callTool(
        const QString& serverId,
        const QString& toolName,
        const QJsonObject& arguments = {},
        int timeoutMs = 30000,
        QString* error = nullptr);

    QString configurationFile() const;
    static QString stateLabel(ConnectionState state);
    static QString permissionLabel(ToolPermission permission);

signals:
    void serversChanged();
    void connectionStateChanged(
        const QString& serverId,
        Nebula::Mcp::ConnectionState state,
        const QString& error);
    void toolsChanged(const QString& serverId);
    void toolCallFinished(
        const QString& serverId,
        const QString& toolName,
        const QString& requestId,
        const Nebula::Mcp::ToolCallResult& result);
    void diagnosticMessage(
        const QString& serverId,
        const QString& message);

private:
    struct Connection;
    struct PendingRequest;

    Connection* connection(const QString& id) const;
    bool sendRequest(
        Connection* connection,
        const QString& method,
        const QJsonObject& parameters,
        int timeoutMs,
        const QString& toolName = QString());
    void sendNotification(
        Connection* connection,
        const QString& method,
        const QJsonObject& parameters = {});
    void handleOutput(Connection* connection);
    void handleMessage(
        Connection* connection,
        const QJsonObject& message);
    void handleRequestTimeout(
        const QString& serverId,
        const QString& requestId);
    void failConnection(
        Connection* connection,
        const QString& error);
    void stopProcess(Connection* connection);
    void setState(
        Connection* connection,
        ConnectionState state,
        const QString& error = QString());
    static ToolCallResult failure(const QString& error);

    QString m_configurationFile;
    QVector<ServerDefinition> m_servers;
    QHash<QString, Connection*> m_connections;
};

} // namespace Nebula::Mcp

Q_DECLARE_METATYPE(Nebula::Mcp::ConnectionState)
Q_DECLARE_METATYPE(Nebula::Mcp::ToolCallResult)
Q_DECLARE_METATYPE(Nebula::Mcp::ToolPermission)
