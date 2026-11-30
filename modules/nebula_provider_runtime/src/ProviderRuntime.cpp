#include "nebula/provider/ProviderRuntime.h"

#include "nebula/plugin/PluginManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

namespace {
Nebula::Plugin::ProviderRole toPluginRole(ChatRole role)
{
    switch (role) {
    case ChatRole::System:
        return Nebula::Plugin::ProviderRole::System;
    case ChatRole::Assistant:
        return Nebula::Plugin::ProviderRole::Assistant;
    case ChatRole::User:
    default:
        return Nebula::Plugin::ProviderRole::User;
    }
}

Nebula::Plugin::ProviderRequest toPluginRequest(const ChatRequest& request)
{
    Nebula::Plugin::ProviderRequest result;
    result.endpoint = request.endpoint;
    result.apiKey = request.apiKey;
    result.model = request.model;
    result.systemPrompt = request.systemPrompt;
    result.stream = request.stream;
    result.temperature = request.temperature;
    result.maxTokens = request.maxTokens;
    result.messages.reserve(request.messages.size());
    for (const ChatMessage& source : request.messages) {
        Nebula::Plugin::ProviderMessage message;
        message.role = toPluginRole(source.role);
        message.content = source.content;
        result.messages.append(message);
    }
    return result;
}
}

ProviderRuntime::ProviderRuntime(
    const QString& applicationDirectory, QObject* parent)
    : QObject(parent)
    , m_builtinClient(new ChatClient(this))
    , m_pluginManager(new Nebula::Plugin::PluginManager(this))
{
    // Keep the fallback and plugin signal contracts identical so both UI
    // frontends can switch implementation without knowing plugin internals.
    connect(m_builtinClient, &ChatClient::started,
        this, &ProviderRuntime::started);
    connect(m_builtinClient, &ChatClient::contentDelta,
        this, &ProviderRuntime::contentDelta);
    connect(m_builtinClient, &ChatClient::reasoningDelta,
        this, &ProviderRuntime::reasoningDelta);
    connect(m_builtinClient, &ChatClient::toolCallsReady,
        this, &ProviderRuntime::toolCallsReady);
    connect(m_builtinClient, &ChatClient::completed,
        this, &ProviderRuntime::completed);
    connect(m_builtinClient, &ChatClient::failed,
        this, &ProviderRuntime::failed);
    connect(m_builtinClient, &ChatClient::canceled,
        this, &ProviderRuntime::canceled);
    discoverPlugin(applicationDirectory);
}

void ProviderRuntime::discoverPlugin(const QString& applicationDirectory)
{
    if (qEnvironmentVariableIsSet("NEBULA_DISABLE_PROVIDER_PLUGINS")) {
        return;
    }

    QStringList candidates;
    const QString overrideDirectory =
        qEnvironmentVariable("NEBULA_PROVIDER_PLUGIN_DIR").trimmed();
    if (!overrideDirectory.isEmpty()) {
        candidates.append(overrideDirectory);
    }
    if (!applicationDirectory.isEmpty()) {
        candidates
            << QDir(applicationDirectory).filePath(
                   QStringLiteral("plugins/providers/openai-compatible"))
            << QDir(applicationDirectory).filePath(
                   QStringLiteral("../plugins/providers/openai-compatible"));
    }

    QStringList directories;
    for (const QString& candidate : candidates) {
        directories.append(candidate);
        const QDir base(candidate);
        if (!base.exists()) {
            continue;
        }
        // Multi-config generators keep build-tree plugins under Debug/ or
        // Release/, while installed packages put the binary directly here.
        const QStringList children = base.entryList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString& child : children) {
            directories.append(base.filePath(child));
        }
    }

    for (const QString& directory : directories) {
        QString error;
        if (!m_pluginManager->scanProviders(directory, &error)) {
            continue;
        }
        const QVector<Nebula::Plugin::ProviderPluginInfo> providers =
            m_pluginManager->availableProviders();
        if (providers.isEmpty()) {
            continue;
        }
        const QString id = providers.first().id;
        m_providerPlugin = m_pluginManager->loadProvider(id, &error);
        if (m_providerPlugin) {
            m_activeProviderId = id;
        }
        return;
    }
}

bool ProviderRuntime::send(const ChatRequest& request)
{
    if (!m_providerPlugin || !request.tools.isEmpty()) {
        m_usingPlugin = false;
        return m_builtinClient->send(request);
    }
    m_usingPlugin = true;
    const bool accepted = m_providerPlugin->send(
        toPluginRequest(request), this);
    if (!accepted) {
        emit failed(QStringLiteral("Provider 插件拒绝了请求"));
    }
    return accepted;
}

void ProviderRuntime::cancel()
{
    if (m_usingPlugin && m_providerPlugin) {
        m_providerPlugin->cancel();
    } else {
        m_builtinClient->cancel();
    }
}

bool ProviderRuntime::isBusy() const
{
    return m_usingPlugin && m_providerPlugin
        ? m_providerPlugin->isBusy() : m_builtinClient->isBusy();
}

bool ProviderRuntime::usesPlugin() const
{
    return m_providerPlugin != nullptr;
}

QString ProviderRuntime::activeProviderId() const
{
    return m_activeProviderId;
}

QString ProviderRuntime::activeBackendName() const
{
    return m_providerPlugin
        ? QStringLiteral("动态 Provider 插件") : QStringLiteral("内置 ChatClient");
}

void ProviderRuntime::providerStarted()
{
    emit started();
}

void ProviderRuntime::providerContentDelta(const QString& text)
{
    emit contentDelta(text);
}

void ProviderRuntime::providerReasoningDelta(const QString& text)
{
    emit reasoningDelta(text);
}

void ProviderRuntime::providerCompleted(const QString& finishReason)
{
    emit completed(finishReason);
}

void ProviderRuntime::providerFailed(const QString& message)
{
    emit failed(message);
}

void ProviderRuntime::providerCanceled()
{
    emit canceled();
}

