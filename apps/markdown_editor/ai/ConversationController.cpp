#include "ConversationController.h"

#include <nebula/provider/ProviderRuntime.h>

#include <algorithm>
#include <utility>

namespace {
constexpr int kMaximumToolRounds = 12;
} // namespace

ConversationController::ConversationController(
    QString applicationDirectory,
    QString conversationFile,
    QObject* parent)
    : QObject(parent)
    , m_client(new ProviderRuntime(std::move(applicationDirectory), this))
    , m_store(std::move(conversationFile))
{
    connect(m_client, &ProviderRuntime::started, this,
            [this] { setBusy(true); });
    connect(m_client, &ProviderRuntime::contentDelta, this,
            [this](const QString& text) {
                appendDelta(&ConversationController::appendContent, text);
            });
    connect(m_client, &ProviderRuntime::reasoningDelta, this,
            [this](const QString& text) {
                appendDelta(&ConversationController::appendReasoning, text);
            });
    connect(m_client, &ProviderRuntime::toolCallsReady, this,
            [this](const ChatToolCalls& calls) {
                m_pendingToolCalls = calls;
                if (Conversation* conversation = current()) {
                    if (m_assistantMessageIndex >= 0
                        && m_assistantMessageIndex
                            < conversation->messages.size()) {
                        conversation->messages[
                            m_assistantMessageIndex].toolCalls = calls;
                    }
                }
                emit contentChanged();
            });
    connect(m_client, &ProviderRuntime::completed, this,
            [this](const QString& finishReason) {
                if (!m_pendingToolCalls.isEmpty()) {
                    if (m_toolRound >= kMaximumToolRounds) {
                        pauseForToolLimit();
                        return;
                    }
                    m_awaitingToolResults = true;
                    emit toolCallsRequested(m_pendingToolCalls);
                    return;
                }
                if (Conversation* conversation = current()) {
                    if (m_assistantMessageIndex >= 0
                        && m_assistantMessageIndex
                            < conversation->messages.size()) {
                        ChatMessage& message =
                            conversation->messages[
                                m_assistantMessageIndex];
                        message.finishReason = finishReason;
                        if (message.content.trimmed().isEmpty()) {
                            message.error = true;
                            message.content =
                                tr("模型没有返回可显示的回答。");
                        }
                    }
                }
                finish(tr("完成"));
            });
    connect(m_client, &ProviderRuntime::failed, this,
            [this](const QString& message) {
                if (Conversation* conversation = current()) {
                    if (m_assistantMessageIndex >= 0
                        && m_assistantMessageIndex
                            < conversation->messages.size()) {
                        ChatMessage& response =
                            conversation->messages[
                                m_assistantMessageIndex];
                        response.error = true;
                        if (response.content.trimmed().isEmpty()) {
                            response.content = message;
                        } else {
                            response.content += QStringLiteral(
                                "\n\n> **请求中断**\n>\n> %1")
                                .arg(message);
                        }
                    }
                }
                finish(tr("请求失败"));
            });
    connect(m_client, &ProviderRuntime::canceled, this, [this] {
        if (Conversation* conversation = current()) {
            if (m_assistantMessageIndex >= 0
                && m_assistantMessageIndex
                    < conversation->messages.size()) {
                ChatMessage& response =
                    conversation->messages[m_assistantMessageIndex];
                response.finishReason =
                    QStringLiteral("canceled");
                if (response.content.trimmed().isEmpty()) {
                    response.content = tr("已停止生成。");
                }
            }
        }
        finish(tr("已停止"));
    });
}

void ConversationController::setConfig(const AppConfig& config)
{
    m_config = config;
}

const AppConfig& ConversationController::config() const
{
    return m_config;
}

void ConversationController::setSkillContext(const QString& context)
{
    m_skillContext = context.trimmed();
}

void ConversationController::setMcpTools(
    const QVector<ChatToolSpec>& tools)
{
    m_mcpTools = tools;
}

bool ConversationController::load(QString* error)
{
    QVector<Conversation> conversations;
    if (!m_store.load(&conversations, error)) {
        return false;
    }
    for (Conversation& conversation : conversations) {
        if (conversation.provider.isEmpty()) {
            conversation.provider = m_config.provider;
        }
        if (conversation.model.isEmpty()) {
            conversation.model = m_config.model;
        }
    }
    std::sort(
        conversations.begin(), conversations.end(),
        [](const Conversation& left, const Conversation& right) {
            return left.updatedAt > right.updatedAt;
        });
    if (conversations.isEmpty()) {
        conversations.append(
            Conversation::create(m_config.provider, m_config.model));
    }
    m_conversations = std::move(conversations);
    m_currentIndex = 0;
    restoreToolLimitPause();
    emit conversationsChanged();
    emit currentConversationChanged(m_currentIndex);
    return true;
}

bool ConversationController::save(QString* error)
{
    return m_store.save(m_conversations, error);
}

const QVector<Conversation>&
ConversationController::conversations() const
{
    return m_conversations;
}

int ConversationController::currentIndex() const
{
    return m_currentIndex;
}

Conversation* ConversationController::current()
{
    if (m_currentIndex < 0
        || m_currentIndex >= m_conversations.size()) {
        return nullptr;
    }
    return &m_conversations[m_currentIndex];
}

const Conversation* ConversationController::current() const
{
    if (m_currentIndex < 0
        || m_currentIndex >= m_conversations.size()) {
        return nullptr;
    }
    return &m_conversations.at(m_currentIndex);
}

Conversation* ConversationController::findById(const QString& id)
{
    for (Conversation& conversation : m_conversations) {
        if (conversation.id == id) {
            return &conversation;
        }
    }
    return nullptr;
}

const Conversation* ConversationController::findById(
    const QString& id) const
{
    for (const Conversation& conversation : m_conversations) {
        if (conversation.id == id) {
            return &conversation;
        }
    }
    return nullptr;
}

bool ConversationController::createConversation()
{
    if (m_busy) {
        return false;
    }
    Conversation* currentConversation = current();
    if (!currentConversation || !currentConversation->isEmpty()) {
        m_conversations.prepend(
            Conversation::create(m_config.provider, m_config.model));
        m_currentIndex = 0;
    }
    m_toolLimitPaused = false;
    m_toolLimitContinuations = 0;
    m_pendingToolCalls.clear();
    m_awaitingToolResults = false;
    emit toolLimitStateChanged(false);
    QString error;
    if (!save(&error)) {
        emit errorOccurred(tr("AI 会话保存失败"), error);
    }
    emit conversationsChanged();
    emit currentConversationChanged(m_currentIndex);
    return true;
}

bool ConversationController::selectConversation(int index)
{
    if (m_busy || index < 0 || index >= m_conversations.size()) {
        return false;
    }
    m_currentIndex = index;
    restoreToolLimitPause();
    emit currentConversationChanged(index);
    return true;
}

bool ConversationController::selectConversation(const QString& id)
{
    for (int index = 0; index < m_conversations.size(); ++index) {
        if (m_conversations.at(index).id == id) {
            return selectConversation(index);
        }
    }
    return false;
}

bool ConversationController::removeConversation(int index)
{
    if (m_busy || index < 0 || index >= m_conversations.size()) {
        return false;
    }
    const int previousIndex = m_currentIndex;
    m_conversations.removeAt(index);
    if (m_conversations.isEmpty()) {
        m_currentIndex = -1;
    } else if (index < previousIndex) {
        m_currentIndex = previousIndex - 1;
    } else if (index == previousIndex) {
        m_currentIndex = qMin(index, m_conversations.size() - 1);
    }
    m_assistantMessageIndex = -1;
    m_toolLimitPaused = false;
    m_toolLimitContinuations = 0;
    m_pendingToolCalls.clear();
    m_awaitingToolResults = false;
    emit toolLimitStateChanged(false);
    QString error;
    if (!save(&error)) {
        emit errorOccurred(tr("AI 会话保存失败"), error);
    }
    emit conversationsChanged();
    emit currentConversationChanged(m_currentIndex);
    return true;
}

bool ConversationController::send(
    const QString& text, ConversationSendError* error)
{
    if (error) {
        *error = ConversationSendError::None;
    }
    if (m_busy || m_toolLimitPaused) {
        if (error) {
            *error = ConversationSendError::Busy;
        }
        return false;
    }
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty()) {
        if (error) {
            *error = ConversationSendError::EmptyMessage;
        }
        return false;
    }
    const QUrl endpoint = normalizedChatEndpoint(m_config.endpoint);
    if (!endpoint.isValid() || endpoint.host().isEmpty()
        || (endpoint.scheme() != QStringLiteral("http")
            && endpoint.scheme() != QStringLiteral("https"))) {
        if (error) {
            *error = ConversationSendError::InvalidEndpoint;
        }
        return false;
    }
    if (m_config.provider == QStringLiteral("deepseek")
        && effectiveApiKey(m_config).isEmpty()) {
        if (error) {
            *error = ConversationSendError::MissingApiKey;
        }
        return false;
    }
    if (m_conversations.isEmpty()) {
        QString loadError;
        if (!load(&loadError)) {
            if (error) {
                *error = ConversationSendError::StartFailed;
            }
            return false;
        }
    }
    if (!current()) {
        m_currentIndex = 0;
    }
    Conversation* conversation = current();
    if (!conversation) {
        if (error) {
            *error = ConversationSendError::StartFailed;
        }
        return false;
    }

    ChatMessage userMessage;
    userMessage.role = ChatRole::User;
    userMessage.content = trimmed;
    conversation->messages.append(userMessage);
    conversation->updateTitleFromFirstMessage();
    conversation->provider = m_config.provider;
    conversation->model =
        conversation->model.isEmpty()
        ? m_config.model : conversation->model;
    conversation->touch();

    m_assistantMessageIndex = conversation->messages.size();
    ChatMessage assistantMessage;
    assistantMessage.role = ChatRole::Assistant;
    conversation->messages.append(assistantMessage);
    m_pendingToolCalls.clear();
    m_toolRound = 0;
    m_toolLimitContinuations = 0;
    m_awaitingToolResults = false;
    m_toolLimitPaused = false;
    emit toolLimitStateChanged(false);

    if (m_currentIndex > 0) {
        const Conversation active = *conversation;
        m_conversations.removeAt(m_currentIndex);
        m_conversations.prepend(active);
        m_currentIndex = 0;
        conversation = current();
    }

    emit conversationsChanged();
    emit currentConversationChanged(m_currentIndex);
    emit contentChanged();
    QString saveError;
    if (!save(&saveError)) {
        emit errorOccurred(tr("AI 会话保存失败"), saveError);
    }
    setBusy(true);
    if (!startCurrentRequest()) {
        if (error) {
            *error = ConversationSendError::StartFailed;
        }
        return false;
    }
    return true;
}

bool ConversationController::continueAfterToolLimit()
{
    if (!m_toolLimitPaused || m_busy
        || m_pendingToolCalls.isEmpty()) {
        return false;
    }
    Conversation* conversation = current();
    if (!conversation || m_assistantMessageIndex < 0
        || m_assistantMessageIndex
            >= conversation->messages.size()) {
        return false;
    }
    ChatMessage& message =
        conversation->messages[m_assistantMessageIndex];
    message.error = false;
    message.finishReason.clear();

    m_toolLimitPaused = false;
    m_awaitingToolResults = true;
    m_toolRound = 0;
    ++m_toolLimitContinuations;
    conversation->touch();
    setBusy(true);
    emit toolLimitStateChanged(false);
    emit contentChanged();
    emit conversationsChanged();
    QString error;
    if (!save(&error)) {
        emit errorOccurred(tr("AI 会话保存失败"), error);
    }
    emit toolCallsRequested(m_pendingToolCalls);
    return true;
}

bool ConversationController::isToolLimitPaused() const
{
    return m_toolLimitPaused;
}

void ConversationController::submitToolResults(
    const QVector<ChatToolResult>& results)
{
    if (!m_busy || !m_awaitingToolResults
        || m_pendingToolCalls.isEmpty()) {
        return;
    }
    Conversation* conversation = current();
    if (!conversation || m_assistantMessageIndex < 0) {
        return;
    }

    QHash<QString, ChatToolResult> byCall;
    for (const ChatToolResult& result : results) {
        if (!result.toolCallId.isEmpty()) {
            byCall.insert(result.toolCallId, result);
        }
    }
    for (const ChatToolCall& call : m_pendingToolCalls) {
        const ChatToolResult supplied = byCall.value(call.id);
        ChatMessage toolMessage;
        toolMessage.role = ChatRole::Tool;
        toolMessage.toolCallId = call.id;
        toolMessage.content =
            supplied.content.trimmed().isEmpty()
            ? tr("工具没有返回可用内容。")
            : supplied.content.left(50000);
        if (supplied.error) {
            toolMessage.content =
                tr("工具调用失败：%1").arg(toolMessage.content);
        }
        conversation->messages.append(toolMessage);
    }
    m_pendingToolCalls.clear();
    m_awaitingToolResults = false;
    ++m_toolRound;

    m_assistantMessageIndex = conversation->messages.size();
    ChatMessage assistantMessage;
    assistantMessage.role = ChatRole::Assistant;
    conversation->messages.append(assistantMessage);
    conversation->touch();
    emit contentChanged();
    emit conversationsChanged();
    QString saveError;
    if (!save(&saveError)) {
        emit errorOccurred(tr("AI 会话保存失败"), saveError);
    }
    startCurrentRequest();
}

bool ConversationController::startCurrentRequest()
{
    Conversation* conversation = current();
    if (!conversation || m_assistantMessageIndex < 0
        || m_assistantMessageIndex
            >= conversation->messages.size()) {
        return false;
    }
    ChatRequest request;
    request.endpoint = normalizedChatEndpoint(m_config.endpoint);
    request.apiKey = m_config.provider == QStringLiteral("ollama")
        ? QString() : effectiveApiKey(m_config);
    request.model = conversation->model;
    request.systemPrompt = m_config.systemPrompt;
    if (!m_skillContext.isEmpty()) {
        if (!request.systemPrompt.trimmed().isEmpty()) {
            request.systemPrompt += QStringLiteral("\n\n");
        }
        request.systemPrompt += m_skillContext;
    }
    if (!m_mcpTools.isEmpty()) {
        if (!request.systemPrompt.trimmed().isEmpty()) {
            request.systemPrompt += QStringLiteral("\n\n");
        }
        request.systemPrompt += tr(
            "可以使用提供的 MCP 工具。只在确有需要时调用；"
            "工具调用会先经过宿主权限检查。不要声称调用了未实际"
            "执行的工具。");
    }
    request.messages =
        conversation->messages.mid(0, m_assistantMessageIndex);
    request.tools = m_mcpTools;
    request.stream = m_config.stream;
    request.temperature = m_config.temperature;
    request.maxTokens = m_config.maxTokens;

    if (m_client->send(request)) {
        return true;
    }
    ChatMessage& response =
        conversation->messages[m_assistantMessageIndex];
    response.error = true;
    response.content = tr("无法启动 AI 请求。");
    finish(tr("请求失败"));
    return false;
}

void ConversationController::cancel()
{
    if (m_awaitingToolResults) {
        if (Conversation* conversation = current()) {
            for (const ChatToolCall& call : m_pendingToolCalls) {
                ChatMessage result;
                result.role = ChatRole::Tool;
                result.toolCallId = call.id;
                result.content = tr("用户取消了此工具调用。");
                conversation->messages.append(result);
            }
            if (m_assistantMessageIndex >= 0
                && m_assistantMessageIndex
                    < conversation->messages.size()
                && conversation->messages[m_assistantMessageIndex]
                       .content.trimmed().isEmpty()) {
                conversation->messages[m_assistantMessageIndex].content =
                    tr("已停止继续调用工具。");
            }
        }
        m_pendingToolCalls.clear();
        m_awaitingToolResults = false;
        finish(tr("已停止"));
    } else if (m_busy) {
        m_client->cancel();
    }
}

bool ConversationController::isBusy() const
{
    return m_busy;
}

void ConversationController::setBusy(bool busy)
{
    if (m_busy == busy) {
        return;
    }
    m_busy = busy;
    emit busyChanged(busy);
}

void ConversationController::pauseForToolLimit()
{
    Conversation* conversation = current();
    if (!conversation || m_assistantMessageIndex < 0
        || m_assistantMessageIndex
            >= conversation->messages.size()
        || m_pendingToolCalls.isEmpty()) {
        finish(tr("请求失败"));
        return;
    }
    ChatMessage& message =
        conversation->messages[m_assistantMessageIndex];
    message.finishReason = QStringLiteral("tool_limit");
    message.error = false;
    if (message.content.trimmed().isEmpty()) {
        message.content = tr(
            "已达到工具调用轮次上限，运行已暂停。");
    }
    m_toolLimitPaused = true;
    m_awaitingToolResults = false;
    conversation->touch();
    setBusy(false);
    QString error;
    if (!save(&error)) {
        emit errorOccurred(tr("AI 会话保存失败"), error);
    }
    emit contentChanged();
    emit conversationsChanged();
    emit toolLimitStateChanged(true);
    emit requestFinished(tr("已暂停：等待继续"));
    emit toolRoundLimitReached(
        m_toolRound, m_pendingToolCalls.size());
}

void ConversationController::restoreToolLimitPause()
{
    m_toolLimitPaused = false;
    m_pendingToolCalls.clear();
    m_assistantMessageIndex = -1;
    Conversation* conversation = current();
    if (conversation && !conversation->messages.isEmpty()) {
        const int lastIndex = conversation->messages.size() - 1;
        const ChatMessage& message =
            conversation->messages.at(lastIndex);
        const bool legacyToolLimit =
            message.error
            && message.content.contains(
                QStringLiteral("工具调用轮次达到上限"));
        if (message.role == ChatRole::Assistant
            && (message.finishReason == QStringLiteral("tool_limit")
                || legacyToolLimit)
            && !message.toolCalls.isEmpty()) {
            m_toolLimitPaused = true;
            m_pendingToolCalls = message.toolCalls;
            m_assistantMessageIndex = lastIndex;
        }
    }
    emit toolLimitStateChanged(m_toolLimitPaused);
    if (m_toolLimitPaused) {
        emit toolRoundLimitReached(
            kMaximumToolRounds, m_pendingToolCalls.size());
    }
}

void ConversationController::finish(const QString& status)
{
    if (Conversation* conversation = current()) {
        conversation->touch();
        conversation->updateTitleFromFirstMessage();
    }
    m_assistantMessageIndex = -1;
    m_pendingToolCalls.clear();
    m_awaitingToolResults = false;
    m_toolRound = 0;
    m_toolLimitPaused = false;
    emit toolLimitStateChanged(false);
    setBusy(false);
    QString error;
    if (!save(&error)) {
        emit errorOccurred(tr("AI 会话保存失败"), error);
    }
    emit contentChanged();
    emit conversationsChanged();
    emit requestFinished(status);
}

void ConversationController::appendDelta(
    void (ConversationController::*append)(const QString&),
    const QString& text)
{
    Conversation* conversation = current();
    if (!conversation || m_assistantMessageIndex < 0
        || m_assistantMessageIndex
            >= conversation->messages.size()) {
        return;
    }
    (this->*append)(text);
    emit contentChanged();
}

void ConversationController::appendContent(const QString& text)
{
    current()->messages[m_assistantMessageIndex].content += text;
}

void ConversationController::appendReasoning(const QString& text)
{
    current()->messages[m_assistantMessageIndex].reasoning += text;
}
