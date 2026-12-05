#pragma once

#include <QString>
#include <QStringList>
#include <QUrl>

/**
 * @brief 应用级模型连接和界面参数。
 *
 * apiKey 只在本次进程内保留；只有 rememberApiKey 为 true 时才写入设置。
 * endpoint 可以填写完整 /chat/completions 地址，也可以填写基础地址。
 */
struct AppConfig {
    QString provider = QStringLiteral("deepseek");
    QUrl endpoint;
    QString model;
    QString apiKey;
    QString systemPrompt;
    /// Interface language preference: system, zh_CN, or en_US.
    QString interfaceLanguage = QStringLiteral("system");
    /// Markdown 渲染后端：md4c、qt、qml 或 webengine。
    QString markdownRenderer = QStringLiteral("md4c");
    bool stream = true;
    bool rememberApiKey = false;
    double temperature = 0.7;
    int maxTokens = 4096;
};

/// 内置服务预设，减少用户手填 URL 和模型名的错误。
namespace AppPresets {
QStringList providerIds();
QString providerLabel(const QString& id);
QUrl defaultEndpoint(const QString& provider);
QString defaultModel(const QString& provider);
QStringList suggestedModels(const QString& provider);
QStringList interfaceLanguageIds();
QString interfaceLanguageLabel(const QString& id);
QString normalizeInterfaceLanguage(const QString& preference);
}

/// 从 QSettings 读取配置，并补全首次启动所需的默认值。
AppConfig loadAppConfig();
/// 保存配置；根据 rememberApiKey 决定是否持久化 API Key。
void saveAppConfig(const AppConfig& config);
/// 返回显式配置或环境变量中的有效 API Key。
QString effectiveApiKey(const AppConfig& config);
/// 将基础 URL 规范化为 Chat Completions 端点。
QUrl normalizedChatEndpoint(const QUrl& endpoint);

