#include "OpenAiCompatibleProviderPlugin.h"

#include "nebula/chat/ChatClient.h"

namespace {
ChatRole toChatRole(Nebula::Plugin::ProviderRole role)
{
    switch (role) {
    case Nebula::Plugin::ProviderRole::System:
        return ChatRole::System;
    case Nebula::Plugin::ProviderRole::Assistant:
        return ChatRole::Assistant;
    case Nebula::Plugin::ProviderRole::User:
    default:
        return ChatRole::User;
    }
}
}

OpenAiCompatibleProviderPlugin::OpenAiCompatibleProviderPlugin(QObject* parent)
    : QObject(parent)
    , m_client(new ChatClient(this))
{
    connect(m_client, &ChatClient::started, this, [this]() {
        if (m_host) {
            m_host->providerStarted();
        }
    });
    connect(m_client, &ChatClient::contentDelta, this,
        [this](const QString& text) {
            if (m_host) {
                m_host->providerContentDelta(text);
            }
        });
    connect(m_client, &ChatClient::reasoningDelta, this,
        [this](const QString& text) {
            if (m_host) {
                m_host->providerReasoningDelta(text);
            }
        });
    connect(m_client, &ChatClient::completed, this,
        [this](const QString& reason) {
            Nebula::Plugin::IChatProviderHost* host = m_host;
            m_host = nullptr;
            if (host) {
                host->providerCompleted(reason);
            }
        });
    connect(m_client, &ChatClient::failed, this,
        [this](const QString& error) {
            Nebula::Plugin::IChatProviderHost* host = m_host;
            m_host = nullptr;
            if (host) {
                host->providerFailed(error);
            }
        });
    connect(m_client, &ChatClient::canceled, this, [this]() {
        Nebula::Plugin::IChatProviderHost* host = m_host;
        m_host = nullptr;
        if (host) {
            host->providerCanceled();
        }
    });
}

Nebula::Plugin::ProviderDescriptor
OpenAiCompatibleProviderPlugin::descriptor() const
{
    Nebula::Plugin::ProviderDescriptor descriptor;
    descriptor.id = QStringLiteral("openai-compatible");
    descriptor.name = QStringLiteral("OpenAI 兼容接口");
    descriptor.description = QStringLiteral(
        "通过 Chat Completions SSE 连接 DeepSeek、Ollama 或自定义服务。");
    descriptor.suggestedModels
        << QStringLiteral("deepseek-chat")
        << QStringLiteral("deepseek-reasoner")
        << QStringLiteral("gpt-4.1-mini")
        << QStringLiteral("qwen-plus");
    descriptor.requiresApiKey = false;
    return descriptor;
}

bool OpenAiCompatibleProviderPlugin::send(
    const Nebula::Plugin::ProviderRequest& request,
    Nebula::Plugin::IChatProviderHost* host)
{
    if (!host || m_client->isBusy()) {
        return false;
    }

    ChatRequest nativeRequest;
    nativeRequest.endpoint = request.endpoint;
    nativeRequest.apiKey = request.apiKey;
    nativeRequest.model = request.model;
    nativeRequest.systemPrompt = request.systemPrompt;
    nativeRequest.stream = request.stream;
    nativeRequest.temperature = request.temperature;
    nativeRequest.maxTokens = request.maxTokens;
    nativeRequest.messages.reserve(request.messages.size());
    for (const Nebula::Plugin::ProviderMessage& source : request.messages) {
        ChatMessage message;
        message.role = toChatRole(source.role);
        message.content = source.content;
        nativeRequest.messages.append(message);
    }

    m_host = host;
    return m_client->send(nativeRequest);
}

void OpenAiCompatibleProviderPlugin::cancel()
{
    m_client->cancel();
}

bool OpenAiCompatibleProviderPlugin::isBusy() const
{
    return m_client->isBusy();
}
