#pragma once

#include "nebula/plugin/ProviderPlugin.h"

#include <QObject>
#include <QtPlugin>

class ChatClient;

/**
 * @brief OpenAI Chat Completions 兼容 Provider 动态插件。
 *
 * 插件内部复用 Nebula::ChatCore 处理 SSE 和协议解析，只在动态库边界上
 * 暴露 PluginApi 的 Qt 基础类型。这样宿主升级界面时不需要重新编译插件，
 * 但插件仍需与宿主保持兼容的 Qt 和 Provider API 版本。
 */
class OpenAiCompatibleProviderPlugin final
    : public QObject
    , public Nebula::Plugin::IChatProviderPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(
        IID "org.nebula.chat.provider/1.0"
        FILE "provider.json")
    Q_INTERFACES(Nebula::Plugin::IChatProviderPlugin)

public:
    explicit OpenAiCompatibleProviderPlugin(QObject* parent = nullptr);

    Nebula::Plugin::ProviderDescriptor descriptor() const override;
    bool send(const Nebula::Plugin::ProviderRequest& request,
              Nebula::Plugin::IChatProviderHost* host) override;
    void cancel() override;
    bool isBusy() const override;

private:
    ChatClient* m_client;
    Nebula::Plugin::IChatProviderHost* m_host = nullptr;
};
