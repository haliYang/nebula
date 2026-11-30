#include <nebula/mcp/McpRuntime.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace Nebula::Mcp {
namespace {

constexpr int kMaximumMessageBytes = 4 * 1024 * 1024;
constexpr int kMaximumTools = 500;
constexpr int kMaximumDiagnosticBytes = 4096;

QString normalizedId(const QString& id)
{
    return id.trimmed();
}

bool validServerId(const QString& id)
{
    static const QRegularExpression pattern(
        QStringLiteral("^[a-z0-9][a-z0-9._-]{0,79}$"));
    return pattern.match(id).hasMatch();
}

QString messageId(const QJsonObject& message)
{
    const QJsonValue id = message.value(QStringLiteral("id"));
    if (id.isString()) {
        return id.toString();
    }
    if (id.isDouble()) {
        return QString::number(id.toDouble(), 'g', 16);
    }
    return QString();
}

QString errorMessage(const QJsonValue& value)
{
    if (value.isObject()) {
        const QString message =
            value.toObject()
                .value(QStringLiteral("message"))
                .toString();
        return message.isEmpty()
            ? QStringLiteral("MCP 服务返回了未说明的错误。")
            : message;
    }
    return value.toString();
}

QString permissionValue(ToolPermission permission)
{
    switch (permission) {
    case ToolPermission::Allow:
        return QStringLiteral("allow");
    case ToolPermission::Deny:
        return QStringLiteral("deny");
    case ToolPermission::Ask:
    default:
        return QStringLiteral("ask");
    }
}

ToolPermission parsePermission(const QString& value)
{
    if (value == QStringLiteral("allow")) {
        return ToolPermission::Allow;
    }
    if (value == QStringLiteral("deny")) {
        return ToolPermission::Deny;
    }
    return ToolPermission::Ask;
}

} // namespace

struct Runtime::PendingRequest
{
    QString method;
    QString toolName;
    QTimer* timeout = nullptr;
};

struct Runtime::Connection
{
    QString serverId;
    QProcess* process = nullptr;
    QByteArray buffer;
    QHash<QString, PendingRequest> pending;
    QVector<ToolDefinition> tools;
    ConnectionState state = ConnectionState::Stopped;
    QString error;
    quint64 nextRequest = 1;
};

Runtime::Runtime(QString configurationFile, QObject* parent)
    : QObject(parent)
    , m_configurationFile(std::move(configurationFile))
{
    qRegisterMetaType<Nebula::Mcp::ConnectionState>();
    qRegisterMetaType<Nebula::Mcp::ToolCallResult>();
}

Runtime::~Runtime()
{
    for (Connection* connection : m_connections) {
        stopProcess(connection);
        delete connection;
    }
}

bool Runtime::load(QString* error)
{
    for (const ServerDefinition& server : m_servers) {
        disconnectServer(server.id);
    }
    m_servers.clear();
    QFile file(m_configurationFile);
    if (!file.exists()) {
        emit serversChanged();
        return true;
    }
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
            *error = tr("MCP 配置无效：%1")
                         .arg(parseError.errorString());
        }
        return false;
    }

    for (const QJsonValue& value :
         document.object()
             .value(QStringLiteral("servers"))
             .toArray()) {
        const QJsonObject object = value.toObject();
        ServerDefinition server;
        server.id = normalizedId(
            object.value(QStringLiteral("id")).toString());
        server.name =
            object.value(QStringLiteral("name")).toString().trimmed();
        server.command =
            object.value(QStringLiteral("command")).toString().trimmed();
        server.workingDirectory =
            object.value(QStringLiteral("workingDirectory"))
                .toString().trimmed();
        server.enabled =
            object.value(QStringLiteral("enabled")).toBool(false);
        for (const QJsonValue& argument :
             object.value(QStringLiteral("arguments")).toArray()) {
            server.arguments.append(argument.toString());
        }
        const QJsonObject environment =
            object.value(QStringLiteral("environment")).toObject();
        for (auto it = environment.begin();
             it != environment.end(); ++it) {
            server.environment.insert(it.key(), it.value().toString());
        }
        const QJsonObject permissions =
            object.value(QStringLiteral("toolPermissions")).toObject();
        for (auto it = permissions.begin();
             it != permissions.end(); ++it) {
            server.toolPermissions.insert(
                it.key(), parsePermission(it.value().toString()));
        }
        const bool duplicate = std::any_of(
            m_servers.cbegin(), m_servers.cend(),
            [&server](const ServerDefinition& existing) {
                return existing.id == server.id;
            });
        if (!validServerId(server.id)
            || server.name.isEmpty()
            || server.command.isEmpty()
            || duplicate) {
            continue;
        }
        m_servers.append(server);
    }
    std::sort(
        m_servers.begin(), m_servers.end(),
        [](const ServerDefinition& left,
           const ServerDefinition& right) {
            return QString::localeAwareCompare(
                       left.name, right.name) < 0;
        });
    emit serversChanged();
    return true;
}

bool Runtime::save(QString* error) const
{
    if (!QDir().mkpath(
            QFileInfo(m_configurationFile).absolutePath())) {
        if (error) {
            *error = tr("无法创建 MCP 配置目录。");
        }
        return false;
    }
    QJsonArray servers;
    for (const ServerDefinition& server : m_servers) {
        QJsonArray arguments;
        for (const QString& argument : server.arguments) {
            arguments.append(argument);
        }
        QJsonObject environment;
        for (auto it = server.environment.cbegin();
             it != server.environment.cend(); ++it) {
            environment.insert(it.key(), it.value());
        }
        QJsonObject toolPermissions;
        for (auto it = server.toolPermissions.cbegin();
             it != server.toolPermissions.cend(); ++it) {
            toolPermissions.insert(
                it.key(), permissionValue(it.value()));
        }
        QJsonObject object;
        object.insert(QStringLiteral("id"), server.id);
        object.insert(QStringLiteral("name"), server.name);
        object.insert(QStringLiteral("command"), server.command);
        object.insert(QStringLiteral("arguments"), arguments);
        object.insert(
            QStringLiteral("workingDirectory"),
            server.workingDirectory);
        object.insert(QStringLiteral("environment"), environment);
        object.insert(
            QStringLiteral("toolPermissions"), toolPermissions);
        object.insert(QStringLiteral("enabled"), server.enabled);
        servers.append(object);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("servers"), servers);

    QSaveFile file(m_configurationFile);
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

const QVector<ServerDefinition>& Runtime::servers() const
{
    return m_servers;
}

const ServerDefinition* Runtime::find(const QString& id) const
{
    const auto it = std::find_if(
        m_servers.cbegin(), m_servers.cend(),
        [&id](const ServerDefinition& server) {
            return server.id == id;
        });
    return it == m_servers.cend() ? nullptr : &*it;
}

bool Runtime::upsertServer(
    const ServerDefinition& server,
    QString* error)
{
    ServerDefinition candidate = server;
    candidate.id = normalizedId(candidate.id);
    candidate.name = candidate.name.trimmed();
    candidate.command = candidate.command.trimmed();
    candidate.workingDirectory =
        candidate.workingDirectory.trimmed();
    if (!validServerId(candidate.id)) {
        if (error) {
            *error = tr("MCP Server ID 只能包含小写字母、数字、点、"
                        "下划线和连字符。");
        }
        return false;
    }
    if (candidate.name.isEmpty() || candidate.command.isEmpty()) {
        if (error) {
            *error = tr("MCP Server 的名称和命令不能为空。");
        }
        return false;
    }

    disconnectServer(candidate.id);
    const QVector<ServerDefinition> previous = m_servers;
    const auto it = std::find_if(
        m_servers.begin(), m_servers.end(),
        [&candidate](const ServerDefinition& existing) {
            return existing.id == candidate.id;
        });
    if (it == m_servers.end()) {
        m_servers.append(candidate);
    } else {
        *it = candidate;
    }
    std::sort(
        m_servers.begin(), m_servers.end(),
        [](const ServerDefinition& left,
           const ServerDefinition& right) {
            return QString::localeAwareCompare(
                       left.name, right.name) < 0;
        });
    if (!save(error)) {
        m_servers = previous;
        return false;
    }
    emit serversChanged();
    return true;
}

bool Runtime::removeServer(
    const QString& id,
    QString* error)
{
    disconnectServer(id);
    const QVector<ServerDefinition> previous = m_servers;
    m_servers.erase(
        std::remove_if(
            m_servers.begin(), m_servers.end(),
            [&id](const ServerDefinition& server) {
                return server.id == id;
            }),
        m_servers.end());
    if (m_servers.size() == previous.size()) {
        if (error) {
            *error = tr("未找到 MCP Server：%1").arg(id);
        }
        return false;
    }
    if (!save(error)) {
        m_servers = previous;
        return false;
    }
    if (Connection* connection = m_connections.take(id)) {
        delete connection;
    }
    emit serversChanged();
    return true;
}

bool Runtime::setEnabled(
    const QString& id, bool enabled,
    QString* error)
{
    const auto it = std::find_if(
        m_servers.begin(), m_servers.end(),
        [&id](const ServerDefinition& server) {
            return server.id == id;
        });
    if (it == m_servers.end()) {
        if (error) {
            *error = tr("未找到 MCP Server：%1").arg(id);
        }
        return false;
    }
    if (!enabled) {
        disconnectServer(id);
    }
    const bool previous = it->enabled;
    it->enabled = enabled;
    if (!save(error)) {
        it->enabled = previous;
        return false;
    }
    emit serversChanged();
    return true;
}

ToolPermission Runtime::toolPermission(
    const QString& serverId,
    const QString& toolName) const
{
    const ServerDefinition* server = find(serverId);
    return server
        ? server->toolPermissions.value(
              toolName, ToolPermission::Ask)
        : ToolPermission::Deny;
}

bool Runtime::setToolPermission(
    const QString& serverId,
    const QString& toolName,
    ToolPermission permission,
    QString* error)
{
    const auto it = std::find_if(
        m_servers.begin(), m_servers.end(),
        [&serverId](const ServerDefinition& server) {
            return server.id == serverId;
        });
    if (it == m_servers.end()) {
        if (error) {
            *error = tr("未找到 MCP Server：%1").arg(serverId);
        }
        return false;
    }
    if (toolName.isEmpty()) {
        if (error) {
            *error = tr("MCP 工具名称不能为空。");
        }
        return false;
    }
    const bool existed = it->toolPermissions.contains(toolName);
    const ToolPermission previous =
        it->toolPermissions.value(toolName, ToolPermission::Ask);
    it->toolPermissions.insert(toolName, permission);
    if (!save(error)) {
        if (existed) {
            it->toolPermissions.insert(toolName, previous);
        } else {
            it->toolPermissions.remove(toolName);
        }
        return false;
    }
    emit serversChanged();
    return true;
}

Runtime::Connection* Runtime::connection(const QString& id) const
{
    return m_connections.value(id, nullptr);
}

bool Runtime::connectServer(const QString& id, QString* error)
{
    const ServerDefinition* server = find(id);
    if (!server) {
        if (error) {
            *error = tr("未找到 MCP Server：%1").arg(id);
        }
        return false;
    }
    if (!server->enabled) {
        if (error) {
            *error = tr("MCP Server 尚未启用。");
        }
        return false;
    }
    Connection* current = connection(id);
    if (current
        && (current->state == ConnectionState::Starting
            || current->state == ConnectionState::Connected)) {
        return true;
    }
    if (current) {
        stopProcess(current);
        current->tools.clear();
        current->pending.clear();
        current->buffer.clear();
    } else {
        current = new Connection;
        current->serverId = id;
        m_connections.insert(id, current);
    }

    auto* process = new QProcess(this);
    current->process = process;
    QProcessEnvironment environment =
        QProcessEnvironment::systemEnvironment();
    for (auto it = server->environment.cbegin();
         it != server->environment.cend(); ++it) {
        environment.insert(it.key(), it.value());
    }
    process->setProcessEnvironment(environment);
    if (!server->workingDirectory.isEmpty()) {
        process->setWorkingDirectory(server->workingDirectory);
    }
    process->setProcessChannelMode(QProcess::SeparateChannels);
    connect(
        process, &QProcess::readyReadStandardOutput,
        this, [this, current] {
            handleOutput(current);
        });
    connect(
        process, &QProcess::readyReadStandardError,
        this, [this, current] {
            if (!current->process) {
                return;
            }
            const QString diagnostic = QString::fromUtf8(
                current->process->readAllStandardError())
                                           .trimmed()
                                           .left(kMaximumDiagnosticBytes);
            if (!diagnostic.isEmpty()) {
                emit diagnosticMessage(
                    current->serverId, diagnostic);
            }
        });
    connect(
        process, &QProcess::errorOccurred,
        this, [this, current](QProcess::ProcessError processError) {
            if (!current->process
                || processError == QProcess::UnknownError) {
                return;
            }
            if (current->state == ConnectionState::Starting
                || current->state == ConnectionState::Connected) {
                failConnection(
                    current,
                    tr("MCP 进程错误：%1")
                        .arg(current->process->errorString()));
            }
        });
    connect(
        process,
        QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
        this,
        [this, current](
            int exitCode, QProcess::ExitStatus exitStatus) {
            if (!current->process) {
                return;
            }
            current->process->deleteLater();
            current->process = nullptr;
            failConnection(
                current,
                exitStatus == QProcess::NormalExit
                    ? tr("MCP 进程已退出（代码 %1）。").arg(exitCode)
                    : tr("MCP 进程异常终止。"));
        });

    setState(current, ConnectionState::Starting);
    process->start(server->command, server->arguments);
    if (!process->waitForStarted(2000)) {
        const QString processError = process->errorString();
        if (error) {
            *error = processError;
        }
        failConnection(
            current,
            tr("无法启动 MCP 进程：%1").arg(processError));
        return false;
    }
    QJsonObject clientInfo;
    clientInfo.insert(
        QStringLiteral("name"),
        QStringLiteral("Nebula Markdown Editor"));
    clientInfo.insert(
        QStringLiteral("version"),
        QStringLiteral("1.0.0"));
    QJsonObject parameters;
    parameters.insert(
        QStringLiteral("protocolVersion"),
        QStringLiteral("2024-11-05"));
    parameters.insert(
        QStringLiteral("capabilities"), QJsonObject());
    parameters.insert(QStringLiteral("clientInfo"), clientInfo);
    if (!sendRequest(
            current, QStringLiteral("initialize"),
            parameters, 8000)) {
        if (error) {
            *error = tr("无法写入 MCP initialize 请求。");
        }
        return false;
    }
    return true;
}

void Runtime::disconnectServer(const QString& id)
{
    Connection* current = connection(id);
    if (!current) {
        return;
    }
    for (PendingRequest& pending : current->pending) {
        if (pending.timeout) {
            pending.timeout->stop();
            pending.timeout->deleteLater();
        }
    }
    current->pending.clear();
    current->buffer.clear();
    current->tools.clear();
    stopProcess(current);
    setState(current, ConnectionState::Stopped);
    emit toolsChanged(id);
}

ConnectionState Runtime::connectionState(const QString& id) const
{
    const Connection* current = connection(id);
    return current ? current->state : ConnectionState::Stopped;
}

QString Runtime::connectionError(const QString& id) const
{
    const Connection* current = connection(id);
    return current ? current->error : QString();
}

bool Runtime::isConnected(const QString& id) const
{
    return connectionState(id) == ConnectionState::Connected;
}

QVector<ToolDefinition> Runtime::tools(
    const QString& serverId) const
{
    const Connection* current = connection(serverId);
    return current ? current->tools : QVector<ToolDefinition>();
}

QString Runtime::callTool(
    const QString& serverId,
    const QString& toolName,
    const QJsonObject& arguments,
    int timeoutMs,
    QString* error)
{
    Connection* current = connection(serverId);
    if (!current || current->state != ConnectionState::Connected) {
        if (error) {
            *error = tr("MCP Server 尚未连接。");
        }
        return QString();
    }
    const bool knownTool = std::any_of(
        current->tools.cbegin(), current->tools.cend(),
        [&toolName](const ToolDefinition& tool) {
            return tool.name == toolName;
        });
    if (!knownTool) {
        if (error) {
            *error = tr("未发现 MCP 工具：%1").arg(toolName);
        }
        return QString();
    }
    QJsonObject parameters;
    parameters.insert(QStringLiteral("name"), toolName);
    parameters.insert(QStringLiteral("arguments"), arguments);
    const quint64 requestNumber = current->nextRequest;
    if (!sendRequest(
            current, QStringLiteral("tools/call"),
            parameters, timeoutMs, toolName)) {
        if (error) {
            *error = tr("无法发送 MCP 工具调用。");
        }
        return QString();
    }
    return QStringLiteral("nebula-%1").arg(requestNumber);
}

QString Runtime::configurationFile() const
{
    return m_configurationFile;
}

QString Runtime::stateLabel(ConnectionState state)
{
    switch (state) {
    case ConnectionState::Connected:
        return tr("已连接");
    case ConnectionState::Starting:
        return tr("连接中");
    case ConnectionState::Error:
        return tr("错误");
    case ConnectionState::Stopped:
        return tr("未连接");
    }
    return tr("未知");
}

QString Runtime::permissionLabel(ToolPermission permission)
{
    switch (permission) {
    case ToolPermission::Allow:
        return tr("始终允许");
    case ToolPermission::Deny:
        return tr("始终拒绝");
    case ToolPermission::Ask:
    default:
        return tr("每次询问");
    }
}

bool Runtime::sendRequest(
    Connection* connection,
    const QString& method,
    const QJsonObject& parameters,
    int timeoutMs,
    const QString& toolName)
{
    if (!connection || !connection->process) {
        return false;
    }
    const QString requestId =
        QStringLiteral("nebula-%1").arg(connection->nextRequest++);
    PendingRequest pending;
    pending.method = method;
    pending.toolName = toolName;
    pending.timeout = new QTimer(this);
    pending.timeout->setSingleShot(true);
    connect(
        pending.timeout, &QTimer::timeout,
        this, [this, serverId = connection->serverId, requestId] {
            handleRequestTimeout(serverId, requestId);
        });
    pending.timeout->start(qMax(1000, timeoutMs));
    connection->pending.insert(requestId, pending);

    QJsonObject request;
    request.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    request.insert(QStringLiteral("id"), requestId);
    request.insert(QStringLiteral("method"), method);
    request.insert(QStringLiteral("params"), parameters);
    const QByteArray data =
        QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n';
    if (connection->process->write(data) != data.size()) {
        PendingRequest failed =
            connection->pending.take(requestId);
        if (failed.timeout) {
            failed.timeout->stop();
            failed.timeout->deleteLater();
        }
        return false;
    }
    return true;
}

void Runtime::sendNotification(
    Connection* connection,
    const QString& method,
    const QJsonObject& parameters)
{
    if (!connection || !connection->process) {
        return;
    }
    QJsonObject notification;
    notification.insert(
        QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    notification.insert(QStringLiteral("method"), method);
    if (!parameters.isEmpty()) {
        notification.insert(QStringLiteral("params"), parameters);
    }
    connection->process->write(
        QJsonDocument(notification).toJson(
            QJsonDocument::Compact)
        + '\n');
}

void Runtime::handleOutput(Connection* connection)
{
    if (!connection || !connection->process) {
        return;
    }
    connection->buffer.append(
        connection->process->readAllStandardOutput());
    if (connection->buffer.size() > kMaximumMessageBytes) {
        failConnection(
            connection,
            tr("MCP 输出超过 4 MB，连接已终止。"));
        return;
    }
    while (true) {
        const qsizetype newline =
            connection->buffer.indexOf('\n');
        if (newline < 0) {
            break;
        }
        QByteArray line = connection->buffer.left(newline).trimmed();
        connection->buffer.remove(0, newline + 1);
        if (line.isEmpty()) {
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(line, &parseError);
        if (parseError.error != QJsonParseError::NoError
            || !document.isObject()) {
            failConnection(
                connection,
                tr("MCP 服务返回了无效 JSON：%1")
                    .arg(parseError.errorString()));
            return;
        }
        handleMessage(connection, document.object());
        if (!m_connections.contains(connection->serverId)
            || m_connections.value(connection->serverId) != connection) {
            return;
        }
    }
}

void Runtime::handleMessage(
    Connection* connection,
    const QJsonObject& message)
{
    if (!connection) {
        return;
    }
    const QString requestId = messageId(message);
    if (requestId.isEmpty()) {
        if (message.value(QStringLiteral("method")).toString()
            == QStringLiteral("notifications/tools/list_changed")
            && connection->state == ConnectionState::Connected) {
            sendRequest(
                connection, QStringLiteral("tools/list"),
                QJsonObject(), 5000);
        }
        return;
    }

    const QString method =
        message.value(QStringLiteral("method")).toString();
    if (!method.isEmpty()) {
        QJsonObject response;
        response.insert(
            QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
        response.insert(
            QStringLiteral("id"), message.value(QStringLiteral("id")));
        if (method == QStringLiteral("ping")) {
            response.insert(
                QStringLiteral("result"), QJsonObject());
        } else {
            QJsonObject error;
            error.insert(QStringLiteral("code"), -32601);
            error.insert(
                QStringLiteral("message"),
                tr("不支持的 MCP Server 请求：%1").arg(method));
            response.insert(QStringLiteral("error"), error);
        }
        if (connection->process) {
            connection->process->write(
                QJsonDocument(response).toJson(
                    QJsonDocument::Compact)
                + '\n');
        }
        return;
    }

    if (!connection->pending.contains(requestId)) {
        return;
    }
    PendingRequest pending = connection->pending.take(requestId);
    if (pending.timeout) {
        pending.timeout->stop();
        pending.timeout->deleteLater();
    }
    if (message.contains(QStringLiteral("error"))) {
        const QString messageText =
            errorMessage(message.value(QStringLiteral("error")));
        if (pending.method == QStringLiteral("tools/call")) {
            emit toolCallFinished(
                connection->serverId, pending.toolName, requestId,
                failure(messageText));
        } else {
            failConnection(connection, messageText);
        }
        return;
    }

    const QJsonObject result =
        message.value(QStringLiteral("result")).toObject();
    if (pending.method == QStringLiteral("initialize")) {
        sendNotification(
            connection,
            QStringLiteral("notifications/initialized"));
        sendRequest(
            connection, QStringLiteral("tools/list"),
            QJsonObject(), 5000);
        return;
    }
    if (pending.method == QStringLiteral("tools/list")) {
        connection->tools.clear();
        for (const QJsonValue& value :
             result.value(QStringLiteral("tools")).toArray()) {
            if (connection->tools.size() >= kMaximumTools) {
                break;
            }
            const QJsonObject object = value.toObject();
            ToolDefinition tool;
            tool.serverId = connection->serverId;
            tool.name =
                object.value(QStringLiteral("name")).toString().trimmed();
            tool.title =
                object.value(QStringLiteral("title")).toString().trimmed();
            tool.description =
                object.value(QStringLiteral("description"))
                    .toString().trimmed();
            tool.inputSchema =
                object.value(QStringLiteral("inputSchema")).toObject();
            tool.readOnly =
                object.value(QStringLiteral("annotations"))
                    .toObject()
                    .value(QStringLiteral("readOnlyHint"))
                    .toBool(false);
            if (!tool.name.isEmpty()) {
                connection->tools.append(tool);
            }
        }
        setState(connection, ConnectionState::Connected);
        emit toolsChanged(connection->serverId);
        return;
    }
    if (pending.method == QStringLiteral("tools/call")) {
        ToolCallResult callResult;
        callResult.success =
            !result.value(QStringLiteral("isError")).toBool(false);
        callResult.result = result;
        if (!callResult.success) {
            callResult.error =
                tr("MCP 工具报告调用失败。");
        }
        emit toolCallFinished(
            connection->serverId, pending.toolName,
            requestId, callResult);
    }
}

void Runtime::handleRequestTimeout(
    const QString& serverId,
    const QString& requestId)
{
    Connection* current = connection(serverId);
    if (!current || !current->pending.contains(requestId)) {
        return;
    }
    PendingRequest pending = current->pending.take(requestId);
    if (pending.timeout) {
        pending.timeout->deleteLater();
    }
    const QString message =
        tr("MCP 请求超时：%1").arg(pending.method);
    if (pending.method == QStringLiteral("tools/call")) {
        emit toolCallFinished(
            serverId, pending.toolName, requestId,
            failure(message));
        return;
    }
    failConnection(current, message);
}

void Runtime::failConnection(
    Connection* connection,
    const QString& error)
{
    if (!connection) {
        return;
    }
    for (PendingRequest& pending : connection->pending) {
        if (pending.timeout) {
            pending.timeout->stop();
            pending.timeout->deleteLater();
        }
    }
    connection->pending.clear();
    connection->buffer.clear();
    connection->tools.clear();
    stopProcess(connection);
    setState(connection, ConnectionState::Error, error);
    emit toolsChanged(connection->serverId);
}

void Runtime::stopProcess(Connection* connection)
{
    if (!connection || !connection->process) {
        return;
    }
    QProcess* process = connection->process;
    connection->process = nullptr;
    process->disconnect(this);
    if (process->state() != QProcess::NotRunning) {
        process->terminate();
        if (!process->waitForFinished(800)) {
            process->kill();
            process->waitForFinished(800);
        }
    }
    process->deleteLater();
}

void Runtime::setState(
    Connection* connection,
    ConnectionState state,
    const QString& error)
{
    if (!connection) {
        return;
    }
    connection->state = state;
    connection->error = error;
    emit connectionStateChanged(
        connection->serverId, state, error);
}

ToolCallResult Runtime::failure(const QString& error)
{
    ToolCallResult result;
    result.error = error;
    return result;
}

} // namespace Nebula::Mcp
