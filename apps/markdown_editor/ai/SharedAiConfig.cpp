#include "SharedAiConfig.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace {
QString defaultSystemPrompt()
{
    return QStringLiteral(
        "你是 Nebula，一位严谨、务实的编程助手。"
        "回答时优先给出可执行的方案，清楚说明假设、取舍和验证方式。"
        "涉及代码时使用 Markdown 围栏代码块，并尽量给出完整、可运行的片段。"
        "如果信息不足，先指出缺少的关键上下文，再给出最合理的推进方式。");
}
} // namespace

AppConfig SharedAiConfig::load()
{
    QSettings settings(
        QStringLiteral("Nebula"),
        QStringLiteral("Nebula Chat"));
    settings.beginGroup(QStringLiteral("api"));
    AppConfig config;
    config.provider = settings.value(
        QStringLiteral("provider"),
        QStringLiteral("deepseek")).toString();
    const QString providerOverride =
        qEnvironmentVariable("NEBULA_AI_PROVIDER").trimmed();
    if (!providerOverride.isEmpty()) {
        config.provider = providerOverride;
    }
    const QUrl defaultEndpoint =
        config.provider == QStringLiteral("ollama")
        ? QUrl(QStringLiteral(
                   "http://localhost:11434/v1/chat/completions"))
        : (config.provider == QStringLiteral("custom")
               ? QUrl()
               : QUrl(QStringLiteral(
                          "https://api.deepseek.com/chat/completions")));
    config.endpoint = QUrl(settings.value(
        QStringLiteral("endpoint"),
        defaultEndpoint.toString()).toString());
    const QString endpointOverride =
        qEnvironmentVariable("NEBULA_AI_ENDPOINT").trimmed();
    if (!endpointOverride.isEmpty()) {
        config.endpoint = QUrl(endpointOverride);
    }
    if (!config.endpoint.isValid() || config.endpoint.isEmpty()) {
        config.endpoint = defaultEndpoint;
    }
    const QString defaultModel =
        config.provider == QStringLiteral("ollama")
        ? QStringLiteral("gpt-oss:20b")
        : (config.provider == QStringLiteral("custom")
               ? QStringLiteral("gpt-4.1-mini")
               : QStringLiteral("deepseek-chat"));
    config.model = settings.value(
        QStringLiteral("model"), defaultModel).toString();
    const QString modelOverride =
        qEnvironmentVariable("NEBULA_AI_MODEL").trimmed();
    if (!modelOverride.isEmpty()) {
        config.model = modelOverride;
    }
    config.apiKey =
        settings.value(QStringLiteral("apiKey")).toString().trimmed();
    const QString apiKeyOverride =
        qEnvironmentVariable("NEBULA_AI_API_KEY").trimmed();
    if (!apiKeyOverride.isEmpty()) {
        config.apiKey = apiKeyOverride;
    }
    config.systemPrompt = settings.value(
        QStringLiteral("systemPrompt"),
        defaultSystemPrompt()).toString();
    config.interfaceLanguage = AppPresets::normalizeInterfaceLanguage(
        settings.value(
            QStringLiteral("interfaceLanguage"),
            QStringLiteral("system")).toString());
    config.markdownRenderer = settings.value(
        QStringLiteral("markdownRenderer"),
        QStringLiteral("webengine")).toString();
    config.stream =
        settings.value(QStringLiteral("stream"), true).toBool();
    config.rememberApiKey = settings.value(
        QStringLiteral("rememberApiKey"), false).toBool();
    config.temperature = settings.value(
        QStringLiteral("temperature"), 0.7).toDouble();
    config.maxTokens =
        settings.value(QStringLiteral("maxTokens"), 4096).toInt();
    settings.endGroup();
    return config;
}

void SharedAiConfig::save(const AppConfig& config)
{
    QSettings settings(
        QStringLiteral("Nebula"),
        QStringLiteral("Nebula Chat"));
    settings.beginGroup(QStringLiteral("api"));
    settings.setValue(QStringLiteral("provider"), config.provider);
    settings.setValue(
        QStringLiteral("endpoint"), config.endpoint.toString());
    settings.setValue(QStringLiteral("model"), config.model);
    settings.setValue(
        QStringLiteral("systemPrompt"), config.systemPrompt);
    settings.setValue(
        QStringLiteral("interfaceLanguage"),
        AppPresets::normalizeInterfaceLanguage(
            config.interfaceLanguage));
    settings.setValue(
        QStringLiteral("markdownRenderer"), config.markdownRenderer);
    settings.setValue(QStringLiteral("stream"), config.stream);
    settings.setValue(
        QStringLiteral("rememberApiKey"), config.rememberApiKey);
    settings.setValue(
        QStringLiteral("temperature"), config.temperature);
    settings.setValue(QStringLiteral("maxTokens"), config.maxTokens);
    if (config.rememberApiKey) {
        settings.setValue(QStringLiteral("apiKey"), config.apiKey);
    } else {
        settings.remove(QStringLiteral("apiKey"));
    }
    settings.endGroup();
    settings.sync();
}

QString SharedAiConfig::conversationPath()
{
    const QString overridePath =
        qEnvironmentVariable(
            "NEBULA_MARKDOWN_AI_CONVERSATIONS_FILE").trimmed();
    if (!overridePath.isEmpty()) {
        return overridePath;
    }
    const QString currentAppData = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    return QDir(QFileInfo(currentAppData).absolutePath())
        .filePath(QStringLiteral("Nebula Chat/conversations.json"));
}
