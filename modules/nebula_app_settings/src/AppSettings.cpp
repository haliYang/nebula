#include "nebula/settings/AppSettings.h"

#include <QCoreApplication>
#include <QSettings>

namespace {
const QString kDefaultSystemPrompt = QStringLiteral(
    "你是 Nebula，一位严谨、务实的编程助手。"
    "回答时优先给出可执行的方案，清楚说明假设、取舍和验证方式。"
    "涉及代码时使用 Markdown 围栏代码块，并尽量给出完整、可运行的片段。"
    "如果信息不足，先指出缺少的关键上下文，再给出最合理的推进方式。");
}

namespace AppPresets {

QStringList providerIds()
{
    return {QStringLiteral("deepseek"),
            QStringLiteral("ollama"),
            QStringLiteral("custom")};
}

QString providerLabel(const QString& id)
{
    if (id == QStringLiteral("deepseek")) {
        return QStringLiteral("DeepSeek API");
    }
    if (id == QStringLiteral("ollama")) {
        return QCoreApplication::translate("AppPresets", "本地 Ollama");
    }
    return QCoreApplication::translate(
        "AppPresets", "自定义兼容接口");
}

QUrl defaultEndpoint(const QString& provider)
{
    if (provider == QStringLiteral("ollama")) {
        return QUrl(QStringLiteral("http://localhost:11434/v1/chat/completions"));
    }
    if (provider == QStringLiteral("custom")) {
        return QUrl();
    }
    return QUrl(QStringLiteral("https://api.deepseek.com/chat/completions"));
}

QString defaultModel(const QString& provider)
{
    if (provider == QStringLiteral("ollama")) {
        return QStringLiteral("gpt-oss:20b");
    }
    if (provider == QStringLiteral("custom")) {
        return QStringLiteral("gpt-4.1-mini");
    }
    return QStringLiteral("deepseek-chat");
}

QStringList suggestedModels(const QString& provider)
{
    if (provider == QStringLiteral("ollama")) {
        return {QStringLiteral("gpt-oss:20b"),
                QStringLiteral("qwen2.5-coder:7b"),
                QStringLiteral("deepseek-r1:7b"),
                QStringLiteral("llama3.1:8b")};
    }
    if (provider == QStringLiteral("deepseek")) {
        return {QStringLiteral("deepseek-chat"),
                QStringLiteral("deepseek-reasoner")};
    }
    return {QStringLiteral("gpt-4.1-mini"),
            QStringLiteral("gpt-4.1"),
            QStringLiteral("qwen-plus"),
            QStringLiteral("deepseek-chat")};
}

QStringList interfaceLanguageIds()
{
    return {QStringLiteral("system"),
            QStringLiteral("zh_CN"),
            QStringLiteral("en_US")};
}

QString interfaceLanguageLabel(const QString& id)
{
    const QString normalized = normalizeInterfaceLanguage(id);
    if (normalized == QStringLiteral("zh_CN")) {
        return QStringLiteral("简体中文");
    }
    if (normalized == QStringLiteral("en_US")) {
        return QStringLiteral("English");
    }
    return QCoreApplication::translate("AppPresets", "跟随系统");
}

QString normalizeInterfaceLanguage(const QString& preference)
{
    const QString value = preference.trimmed().toLower().replace(
        QLatin1Char('-'), QLatin1Char('_'));
    if (value == QStringLiteral("zh")
        || value == QStringLiteral("zh_cn")
        || value == QStringLiteral("zh_hans")) {
        return QStringLiteral("zh_CN");
    }
    if (value == QStringLiteral("en")
        || value == QStringLiteral("en_us")) {
        return QStringLiteral("en_US");
    }
    return QStringLiteral("system");
}

} // namespace AppPresets

AppConfig loadAppConfig()
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("api"));

    AppConfig config;
    config.provider = settings.value(
        QStringLiteral("provider"), AppPresets::providerIds().first()).toString();
    if (!AppPresets::providerIds().contains(config.provider)) {
        config.provider = QStringLiteral("deepseek");
    }

    // 当用户更换 provider 时，空/无效地址回退到该 provider 的官方预设。
    config.endpoint = QUrl(settings.value(
        QStringLiteral("endpoint"),
        AppPresets::defaultEndpoint(config.provider).toString()).toString());
    if (!config.endpoint.isValid() || config.endpoint.isEmpty()) {
        config.endpoint = AppPresets::defaultEndpoint(config.provider);
    }

    config.model = settings.value(
        QStringLiteral("model"), AppPresets::defaultModel(config.provider)).toString();
    config.apiKey = settings.value(QStringLiteral("apiKey")).toString().trimmed();
    config.systemPrompt = settings.value(
        QStringLiteral("systemPrompt"), kDefaultSystemPrompt).toString();
    config.interfaceLanguage = AppPresets::normalizeInterfaceLanguage(
        settings.value(
            QStringLiteral("interfaceLanguage"),
            QStringLiteral("system")).toString());
    config.markdownRenderer = settings.value(
        QStringLiteral("markdownRenderer"), QStringLiteral("md4c")).toString();
    const QString rendererOverride =
        qEnvironmentVariable("NEBULA_MARKDOWN_RENDERER").trimmed();
    if (!rendererOverride.isEmpty()) {
        config.markdownRenderer = rendererOverride;
    }
    config.stream = settings.value(QStringLiteral("stream"), true).toBool();
    config.rememberApiKey = settings.value(
        QStringLiteral("rememberApiKey"), false).toBool();
    config.temperature = settings.value(
        QStringLiteral("temperature"), 0.7).toDouble();
    config.maxTokens = settings.value(
        QStringLiteral("maxTokens"), 4096).toInt();
    settings.endGroup();
    return config;
}

void saveAppConfig(const AppConfig& config)
{
    QSettings settings;
    settings.beginGroup(QStringLiteral("api"));
    settings.setValue(QStringLiteral("provider"), config.provider);
    settings.setValue(QStringLiteral("endpoint"), config.endpoint.toString());
    settings.setValue(QStringLiteral("model"), config.model);
    settings.setValue(QStringLiteral("systemPrompt"), config.systemPrompt);
    settings.setValue(QStringLiteral("interfaceLanguage"),
                      AppPresets::normalizeInterfaceLanguage(
                          config.interfaceLanguage));
    settings.setValue(QStringLiteral("markdownRenderer"),
                      config.markdownRenderer);
    settings.setValue(QStringLiteral("stream"), config.stream);
    settings.setValue(QStringLiteral("rememberApiKey"), config.rememberApiKey);
    settings.setValue(QStringLiteral("temperature"), config.temperature);
    settings.setValue(QStringLiteral("maxTokens"), config.maxTokens);
    if (config.rememberApiKey) {
        settings.setValue(QStringLiteral("apiKey"), config.apiKey);
    } else {
        settings.remove(QStringLiteral("apiKey"));
    }
    settings.endGroup();
}

QString effectiveApiKey(const AppConfig& config)
{
    if (!config.apiKey.trimmed().isEmpty()) {
        return config.apiKey.trimmed();
    }

    // 显式配置优先；环境变量用于 CI、临时运行以及避免把密钥写入设置。
    const QString deepSeekKey = qEnvironmentVariable("DEEPSEEK_API_KEY").trimmed();
    if (!deepSeekKey.isEmpty()) {
        return deepSeekKey;
    }
    return qEnvironmentVariable("OPENAI_API_KEY").trimmed();
}

QUrl normalizedChatEndpoint(const QUrl& endpoint)
{
    QUrl normalized = endpoint;
    QString path = normalized.path();
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    // 同时接受 https://host/v1 和完整 /chat/completions 两种输入方式。
    if (!path.endsWith(QStringLiteral("/chat/completions"))) {
        path += QStringLiteral("/chat/completions");
    }
    normalized.setPath(path);
    return normalized;
}


