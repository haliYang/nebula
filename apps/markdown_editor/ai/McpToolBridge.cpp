#include "McpToolBridge.h"

#include "../novel/NovelToolBridge.h"

#include <nebula/mcp/McpRuntime.h>
#include <nebula/skills/SkillRuntime.h>

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>

#include <algorithm>

namespace {
constexpr int kMaximumExposedTools = 96;
constexpr int kMaximumSchemaBytes = 64 * 1024;
constexpr int kMaximumSkillToolDescription = 12000;
const QString kSkillReadToolName =
    QStringLiteral("nebula_skill_read");

QString exposedToolName(
    const QString& serverId, const QString& toolName)
{
    QString value =
        QStringLiteral("mcp_%1_%2").arg(serverId, toolName);
    value.replace(
        QRegularExpression(QStringLiteral("[^A-Za-z0-9_]")),
        QStringLiteral("_"));
    if (value.size() > 64) {
        const QString hash =
            QString::fromLatin1(
                QCryptographicHash::hash(
                    value.toUtf8(),
                    QCryptographicHash::Sha1)
                    .toHex()
                    .left(8));
        value = value.left(55) + QLatin1Char('_') + hash;
    }
    return value;
}
} // namespace

McpToolBridge::McpToolBridge(
    Nebula::Mcp::Runtime* runtime,
    QObject* parent,
    Nebula::Skills::Runtime* skillRuntime,
    Nebula::Novel::Project* novelProject)
    : QObject(parent)
    , m_runtime(runtime)
    , m_skillRuntime(skillRuntime)
{
    if (novelProject) {
        m_novelToolBridge = new NovelToolBridge(novelProject, this);
    }
    qRegisterMetaType<McpToolBinding>();
    connect(
        runtime,
        &Nebula::Mcp::Runtime::toolCallFinished,
        this,
        [this](
            const QString&,
            const QString&,
            const QString& requestId,
            const Nebula::Mcp::ToolCallResult& result) {
            if (!m_mcpRequests.contains(requestId)
                || m_currentCall < 0
                || m_currentCall >= m_calls.size()) {
                return;
            }
            const QString callId =
                m_mcpRequests.take(requestId);
            ChatToolResult toolResult;
            toolResult.toolCallId = callId;
            toolResult.error = !result.success;
            if (result.success) {
                toolResult.content = QString::fromUtf8(
                    QJsonDocument(result.result)
                        .toJson(QJsonDocument::Compact))
                                         .left(50000);
            } else {
                toolResult.content = result.error;
            }
            m_results.append(toolResult);
            requestNextApproval();
        });
    connect(
        runtime,
        &Nebula::Mcp::Runtime::connectionStateChanged,
        this,
        [this](
            const QString& serverId,
            Nebula::Mcp::ConnectionState state) {
            if (state == Nebula::Mcp::ConnectionState::Connected
                || state == Nebula::Mcp::ConnectionState::Starting
                || !isRunning() || m_mcpRequests.isEmpty()) {
                return;
            }
            const bool affectsCurrent =
                m_currentCall >= 0 && m_currentCall < m_calls.size()
                && m_bindings.contains(m_calls.at(m_currentCall).name)
                && m_bindings.value(
                       m_calls.at(m_currentCall).name).serverId
                    == serverId;
            if (affectsCurrent) {
                for (auto it = m_mcpRequests.begin();
                     it != m_mcpRequests.end();) {
                    if (m_bindings.value(
                            m_calls.at(m_currentCall).name).serverId
                        == serverId) {
                        appendFailure(
                            it.value(),
                            tr("MCP Server 在工具调用期间断开连接。"));
                        it = m_mcpRequests.erase(it);
                    } else {
                        ++it;
                    }
                }
                requestNextApproval();
            }
        });
}

void McpToolBridge::refresh()
{
    if (isRunning()) {
        return;
    }
    m_toolSpecs.clear();
    m_bindings.clear();
    bool full = false;
    for (const Nebula::Mcp::ServerDefinition& server :
         m_runtime->servers()) {
        if (!m_runtime->isConnected(server.id)) {
            continue;
        }
        for (const Nebula::Mcp::ToolDefinition& tool :
             m_runtime->tools(server.id)) {
            if (m_toolSpecs.size() >= kMaximumExposedTools) {
                full = true;
                break;
            }
            McpToolBinding binding;
            binding.exposedName =
                exposedToolName(server.id, tool.name);
            binding.serverId = server.id;
            binding.serverName = server.name;
            binding.toolName = tool.name;
            binding.description = tool.description;
            binding.readOnly = tool.readOnly;
            if (m_bindings.contains(binding.exposedName)) {
                continue;
            }

            ChatToolSpec spec;
            spec.name = binding.exposedName;
            spec.description =
                tr("MCP Server“%1”提供工具“%2”。%3%4")
                    .arg(
                        server.name,
                        tool.title.isEmpty()
                            ? tool.name : tool.title,
                        tool.description,
                        tool.readOnly
                            ? tr(" 此工具声明为只读，但仍需宿主审批。")
                            : tr(" 此工具可能产生副作用。"));
            spec.parameters = tool.inputSchema;
            if (spec.parameters.isEmpty()) {
                spec.parameters.insert(
                    QStringLiteral("type"),
                    QStringLiteral("object"));
            } else if (QJsonDocument(spec.parameters)
                           .toJson(QJsonDocument::Compact)
                           .size()
                       > kMaximumSchemaBytes) {
                continue;
            }
            spec.description = spec.description.left(4000);
            m_toolSpecs.append(spec);
            m_bindings.insert(binding.exposedName, binding);
        }
        if (full) {
            break;
        }
    }

    if (m_skillRuntime && m_toolSpecs.size() < kMaximumExposedTools) {
        QStringList catalog;
        for (const Nebula::Skills::Skill& skill :
             m_skillRuntime->enabledSkills()) {
            for (const Nebula::Skills::SkillResource& resource :
                 skill.resources) {
                if (resource.kind != Nebula::Skills::ResourceKind::Reference
                    || !resource.text) {
                    continue;
                }
                const QString description =
                    resource.description.isEmpty()
                    ? resource.title : resource.description;
                catalog.append(
                    QStringLiteral("- %1 :: %2 — %3")
                        .arg(skill.id, resource.path, description));
            }
        }
        if (!catalog.isEmpty()) {
            QJsonObject skillProperty;
            skillProperty.insert(
                QStringLiteral("type"), QStringLiteral("string"));
            skillProperty.insert(
                QStringLiteral("description"),
                tr("已启用 Skill 的 ID。"));
            QJsonObject pathProperty;
            pathProperty.insert(
                QStringLiteral("type"), QStringLiteral("string"));
            pathProperty.insert(
                QStringLiteral("description"),
                tr("Skill 目录内的 references 相对路径。"));
            QJsonObject properties;
            properties.insert(QStringLiteral("skill"), skillProperty);
            properties.insert(QStringLiteral("path"), pathProperty);
            QJsonArray required;
            required.append(QStringLiteral("skill"));
            required.append(QStringLiteral("path"));
            QJsonObject parameters;
            parameters.insert(
                QStringLiteral("type"), QStringLiteral("object"));
            parameters.insert(
                QStringLiteral("properties"), properties);
            parameters.insert(QStringLiteral("required"), required);
            parameters.insert(
                QStringLiteral("additionalProperties"), false);

            ChatToolSpec spec;
            spec.name = kSkillReadToolName;
            spec.description =
                tr("按需读取已启用 Skill 的 references 文档。"
                   "只在 SKILL.md 指向需要详细规则时调用；"
                   "路径必须来自以下清单：\n%1")
                    .arg(catalog.join(QLatin1Char('\n')))
                    .left(kMaximumSkillToolDescription);
            spec.parameters = parameters;
            m_toolSpecs.append(spec);
        }
    }
    if (m_novelToolBridge
        && m_toolSpecs.size() < kMaximumExposedTools) {
        for (const ChatToolSpec& spec :
             m_novelToolBridge->toolSpecs()) {
            if (m_toolSpecs.size() >= kMaximumExposedTools) {
                break;
            }
            m_toolSpecs.append(spec);
        }
    }
}

QVector<ChatToolSpec> McpToolBridge::toolSpecs() const
{
    return m_toolSpecs;
}

bool McpToolBridge::isRunning() const
{
    return m_currentCall >= 0;
}

void McpToolBridge::execute(const ChatToolCalls& calls)
{
    if (isRunning()) {
        return;
    }
    m_calls = calls;
    m_results.clear();
    m_mcpRequests.clear();
    m_currentCall = -1;
    if (m_calls.isEmpty()) {
        finishExecution();
        return;
    }
    requestNextApproval();
}

void McpToolBridge::resolveApproval(
    const QString& toolCallId, bool approved)
{
    if (!isRunning() || m_currentCall >= m_calls.size()
        || m_calls.at(m_currentCall).id != toolCallId) {
        return;
    }
    const ChatToolCall& call = m_calls.at(m_currentCall);
    const McpToolBinding binding =
        m_bindings.value(call.name);
    if (!approved) {
        appendFailure(
            call.id, tr("用户拒绝了此 MCP 工具调用。"));
        requestNextApproval();
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument arguments = QJsonDocument::fromJson(
        call.arguments.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !arguments.isObject()) {
        appendFailure(
            call.id,
            parseError.error == QJsonParseError::NoError
                ? tr("模型提供的工具参数不是 JSON 对象。")
                : parseError.errorString());
        requestNextApproval();
        return;
    }
    executeCurrentCall(binding, arguments.object());
}

void McpToolBridge::cancel()
{
    if (!isRunning()) {
        return;
    }
    for (int index = qMax(0, m_currentCall);
         index < m_calls.size(); ++index) {
        const bool alreadyFinished = std::any_of(
            m_results.cbegin(), m_results.cend(),
            [&](const ChatToolResult& result) {
                return result.toolCallId == m_calls.at(index).id;
            });
        if (!alreadyFinished) {
            appendFailure(
                m_calls.at(index).id,
                tr("用户取消了此 MCP 工具调用。"));
        }
    }
    m_mcpRequests.clear();
    m_currentCall = -1;
    finishExecution();
}

void McpToolBridge::requestNextApproval()
{
    while (++m_currentCall < m_calls.size()) {
        const ChatToolCall& call = m_calls.at(m_currentCall);
        if (m_novelToolBridge
            && m_novelToolBridge->handles(call.name)) {
            QJsonParseError parseError;
            const QJsonDocument document = QJsonDocument::fromJson(
                call.arguments.toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError
                || !document.isObject()) {
                appendFailure(
                    call.id,
                    parseError.error == QJsonParseError::NoError
                        ? tr("小说工具参数不是 JSON 对象。")
                        : parseError.errorString());
                continue;
            }
            m_results.append(
                m_novelToolBridge->execute(call, document.object()));
            continue;
        }
        if (call.name == kSkillReadToolName) {
            QJsonParseError parseError;
            const QJsonDocument document = QJsonDocument::fromJson(
                call.arguments.toUtf8(), &parseError);
            if (parseError.error != QJsonParseError::NoError
                || !document.isObject()) {
                appendFailure(
                    call.id,
                    parseError.error == QJsonParseError::NoError
                        ? tr("Skill 资源参数不是 JSON 对象。")
                        : parseError.errorString());
                continue;
            }
            executeSkillRead(call, document.object());
            return;
        }
        if (!m_bindings.contains(call.name)) {
            appendFailure(
                call.id, tr("未找到工具映射：%1").arg(call.name));
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(
            call.arguments.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError
            || !document.isObject()) {
            appendFailure(
                call.id,
                parseError.error == QJsonParseError::NoError
                    ? tr("模型提供的工具参数不是 JSON 对象。")
                    : parseError.errorString());
            continue;
        }
        const McpToolBinding binding =
            m_bindings.value(call.name);
        const Nebula::Mcp::ToolPermission permission =
            m_runtime->toolPermission(
                binding.serverId, binding.toolName);
        if (permission == Nebula::Mcp::ToolPermission::Deny) {
            appendFailure(
                call.id,
                tr("工具授权策略禁止此 MCP 工具调用。"));
            continue;
        }
        if (permission == Nebula::Mcp::ToolPermission::Allow) {
            executeCurrentCall(binding, document.object());
            return;
        }
        emit approvalRequested(
            call, document.object(), binding);
        return;
    }
    m_currentCall = -1;
    finishExecution();
}

void McpToolBridge::executeCurrentCall(
    const McpToolBinding& binding,
    const QJsonObject& arguments)
{
    if (!isRunning() || m_currentCall < 0
        || m_currentCall >= m_calls.size()) {
        return;
    }
    const ChatToolCall& call = m_calls.at(m_currentCall);
    QString error;
    const QString requestId = m_runtime->callTool(
        binding.serverId, binding.toolName,
        arguments, 30000, &error);
    if (requestId.isEmpty()) {
        appendFailure(call.id, error);
        requestNextApproval();
        return;
    }
    m_mcpRequests.insert(requestId, call.id);
}

void McpToolBridge::executeSkillRead(
    const ChatToolCall& call,
    const QJsonObject& arguments)
{
    if (!m_skillRuntime) {
        appendFailure(call.id, tr("Skill Runtime 不可用。"));
        requestNextApproval();
        return;
    }
    const QString skillId =
        arguments.value(QStringLiteral("skill")).toString().trimmed();
    const QString path =
        arguments.value(QStringLiteral("path")).toString().trimmed();
    if (skillId.isEmpty() || path.isEmpty()) {
        appendFailure(
            call.id, tr("必须提供 Skill ID 和资源路径。"));
        requestNextApproval();
        return;
    }
    const Nebula::Skills::Skill* skill =
        m_skillRuntime->find(skillId);
    if (!skill || !skill->enabled) {
        appendFailure(
            call.id,
            tr("Skill 不存在或尚未启用：%1").arg(skillId));
        requestNextApproval();
        return;
    }
    QString error;
    const QString content = m_skillRuntime->readResource(
        skillId, path, 64 * 1024, &error);
    if (!error.isEmpty()) {
        appendFailure(call.id, error);
        requestNextApproval();
        return;
    }
    QJsonObject result;
    result.insert(QStringLiteral("skill"), skillId);
    result.insert(QStringLiteral("path"), path);
    result.insert(QStringLiteral("content"), content);
    ChatToolResult toolResult;
    toolResult.toolCallId = call.id;
    toolResult.content = QString::fromUtf8(
        QJsonDocument(result).toJson(QJsonDocument::Compact));
    m_results.append(toolResult);
    requestNextApproval();
}

void McpToolBridge::finishExecution()
{
    const QVector<ChatToolResult> results = m_results;
    m_calls.clear();
    m_results.clear();
    m_mcpRequests.clear();
    m_currentCall = -1;
    emit finished(results);
}

void McpToolBridge::appendFailure(
    const QString& toolCallId, const QString& error)
{
    ChatToolResult result;
    result.toolCallId = toolCallId;
    result.content = error;
    result.error = true;
    m_results.append(result);
}
