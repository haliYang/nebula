#pragma once

#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>
#include <QtPlugin>

/**
 * @brief Nebula Provider 动态插件 ABI。
 *
 * 接口只使用 Qt 基础类型，不暴露 ChatClient、MainWindow 或应用内部单例。
 * 插件通过 IChatProviderHost 回调宿主，因此可以独立发布并被任何加载了
 * PluginApi 的 Qt 宿主使用。
 */
namespace Nebula::Plugin {

inline constexpr int kProviderApiVersion = 1;
inline constexpr const char* kProviderPluginIid =
    "org.nebula.chat.provider/1.0";

enum class ProviderRole {
    System,
    User,
    Assistant
};

struct ProviderMessage {
    ProviderRole role = ProviderRole::User;
    QString content;
};

struct ProviderRequest {
    QUrl endpoint;
    QString apiKey;
    QString model;
    QString systemPrompt;
    QVector<ProviderMessage> messages;
    bool stream = true;
    double temperature = 0.7;
    int maxTokens = 4096;
};

struct ProviderDescriptor {
    QString id;
    QString name;
    QString description;
    QStringList suggestedModels;
    bool requiresApiKey = false;
};

/**
 * @brief 插件回调宿主。
 *
 * 回调在插件实例所属线程触发。宿主必须保证回调对象存活到 completed、
 * failed 或 canceled 之一发生。
 */
class IChatProviderHost
{
public:
    virtual ~IChatProviderHost() = default;

    virtual void providerStarted() = 0;
    virtual void providerContentDelta(const QString& text) = 0;
    virtual void providerReasoningDelta(const QString& text) = 0;
    virtual void providerCompleted(const QString& finishReason) = 0;
    virtual void providerFailed(const QString& message) = 0;
    virtual void providerCanceled() = 0;
};

class IChatProviderPlugin
{
public:
    virtual ~IChatProviderPlugin() = default;

    virtual ProviderDescriptor descriptor() const = 0;
    virtual bool send(const ProviderRequest& request,
                      IChatProviderHost* host) = 0;
    virtual void cancel() = 0;
    virtual bool isBusy() const = 0;
};

} // namespace Nebula::Plugin

Q_DECLARE_INTERFACE(
    Nebula::Plugin::IChatProviderPlugin,
    "org.nebula.chat.provider/1.0")

