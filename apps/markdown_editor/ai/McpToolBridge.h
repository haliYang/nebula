#pragma once

#include <nebula/chat/ChatTypes.h>

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QVector>

namespace Nebula::Mcp {
class Runtime;
}
namespace Nebula::Skills {
class Runtime;
}
namespace Nebula::Novel {
class Project;
}
class NovelToolBridge;

struct McpToolBinding
{
    QString exposedName;
    QString serverId;
    QString serverName;
    QString toolName;
    QString description;
    bool readOnly = false;
};

class McpToolBridge final : public QObject
{
    Q_OBJECT

public:
    explicit McpToolBridge(
        Nebula::Mcp::Runtime* runtime,
        QObject* parent = nullptr,
        Nebula::Skills::Runtime* skillRuntime = nullptr,
        Nebula::Novel::Project* novelProject = nullptr);

    void refresh();
    QVector<ChatToolSpec> toolSpecs() const;
    bool isRunning() const;

    void execute(const ChatToolCalls& calls);
    void resolveApproval(
        const QString& toolCallId, bool approved);
    void cancel();

signals:
    void approvalRequested(
        const ChatToolCall& call,
        const QJsonObject& arguments,
        const McpToolBinding& binding);
    void finished(const QVector<ChatToolResult>& results);

private:
    void requestNextApproval();
    void executeCurrentCall(
        const McpToolBinding& binding,
        const QJsonObject& arguments);
    void executeSkillRead(
        const ChatToolCall& call,
        const QJsonObject& arguments);
    void finishExecution();
    void appendFailure(
        const QString& toolCallId, const QString& error);

    Nebula::Mcp::Runtime* m_runtime = nullptr;
    Nebula::Skills::Runtime* m_skillRuntime = nullptr;
    NovelToolBridge* m_novelToolBridge = nullptr;
    QVector<ChatToolSpec> m_toolSpecs;
    QHash<QString, McpToolBinding> m_bindings;
    ChatToolCalls m_calls;
    QVector<ChatToolResult> m_results;
    QHash<QString, QString> m_mcpRequests;
    int m_currentCall = -1;
};

Q_DECLARE_METATYPE(McpToolBinding)
