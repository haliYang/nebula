#pragma once

#include "nebula/chat/ChatClient.h"
#include "nebula/plugin/ProviderPlugin.h"

#include <QObject>

namespace Nebula::Plugin {
class PluginManager;
}

/**
 * @brief Provider 插件与内置 ChatClient 的统一运行时。
 *
 * 宿主只依赖本类的 send/cancel/isBusy 和与 ChatClient 相同的信号。发现并
 * 加载兼容 Provider 插件时优先使用插件；插件目录缺失、加载失败或禁用插件
 * 时自动回退到内置 ChatClient，保证桌面功能不会因插件部署问题不可用。
 */
class ProviderRuntime final
    : public QObject
    , public Nebula::Plugin::IChatProviderHost
{
    Q_OBJECT

public:
    explicit ProviderRuntime(
        const QString& applicationDirectory = QString(),
        QObject* parent = nullptr);

    bool send(const ChatRequest& request);
    void cancel();
    bool isBusy() const;

    bool usesPlugin() const;
    QString activeProviderId() const;
    QString activeBackendName() const;

    void providerStarted() override;
    void providerContentDelta(const QString& text) override;
    void providerReasoningDelta(const QString& text) override;
    void providerCompleted(const QString& finishReason) override;
    void providerFailed(const QString& message) override;
    void providerCanceled() override;

signals:
    void started();
    void contentDelta(const QString& text);
    void reasoningDelta(const QString& text);
    void toolCallsReady(const ChatToolCalls& calls);
    void completed(const QString& finishReason);
    void failed(const QString& message);
    void canceled();

private:
    void discoverPlugin(const QString& applicationDirectory);

    ChatClient* m_builtinClient;
    Nebula::Plugin::PluginManager* m_pluginManager;
    Nebula::Plugin::IChatProviderPlugin* m_providerPlugin = nullptr;
    QString m_activeProviderId;
    bool m_usingPlugin = false;
};

