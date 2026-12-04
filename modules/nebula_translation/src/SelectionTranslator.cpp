#include <nebula/translation/SelectionTranslator.h>

#include <nebula/chat/ChatClient.h>

#include <QTimer>

namespace Nebula::Translation {

SelectionTranslator::SelectionTranslator(QObject* parent)
    : QObject(parent)
    , m_client(new ChatClient(this))
{
    connect(
        m_client, &ChatClient::contentDelta,
        this, [this](const QString& text) {
            m_accumulated += text;
        });
    connect(
        m_client, &ChatClient::completed,
        this, [this](const QString&) {
            const QString translation =
                normalizedResult(m_accumulated);
            if (translation.isEmpty()) {
                emit translationFailed(
                    m_source, tr("翻译服务没有返回内容。"));
                return;
            }
            if (!m_cacheKey.isEmpty()) {
                m_cache.insert(m_cacheKey, translation);
            }
            emit translationReady(m_source, translation);
        });
    connect(
        m_client, &ChatClient::failed,
        this, [this](const QString& message) {
            emit translationFailed(m_source, message);
        });
    connect(
        m_client, &ChatClient::canceled,
        this, [this] {
            emit translationCanceled(m_source);
        });
}

void SelectionTranslator::translate(
    const QString& english,
    const SelectionTranslationConfig& config)
{
    const QString source = english.trimmed();
    if (source.isEmpty()) {
        emit translationFailed(
            source, tr("没有可翻译的文本。"));
        return;
    }
    if (m_client->isBusy()) {
        emit translationFailed(
            source, tr("上一段文字仍在翻译中。"));
        return;
    }
    if (!config.endpoint.isValid()
        || config.endpoint.isEmpty()
        || config.model.trimmed().isEmpty()) {
        emit translationFailed(
            source,
            tr("请先在设置中配置 AI 服务和模型。"));
        return;
    }

    m_source = source;
    m_accumulated.clear();
    m_cacheKey = cacheKey(source, config);
    if (m_cache.contains(m_cacheKey)) {
        const QString cached = m_cache.value(m_cacheKey);
        QTimer::singleShot(0, this, [this, cached] {
            emit translationReady(m_source, cached);
        });
        return;
    }

    ChatRequest request;
    request.endpoint = config.endpoint;
    request.apiKey = config.apiKey.trimmed();
    request.model = config.model.trimmed();
    request.systemPrompt = systemPrompt();
    request.stream = false;
    request.temperature = 0.1;
    request.maxTokens =
        qBound(256, source.size() * 2 + 128, 4096);
    ChatMessage message;
    message.role = ChatRole::User;
    message.content = source;
    request.messages.append(message);

    emit translationStarted(m_source);
    if (!m_client->send(request)) {
        emit translationFailed(
            m_source, tr("无法启动翻译请求。"));
    }
}

void SelectionTranslator::cancel()
{
    m_client->cancel();
}

bool SelectionTranslator::isBusy() const
{
    return m_client->isBusy();
}

QString SelectionTranslator::systemPrompt()
{
    return QStringLiteral(
        "You are an English-to-Simplified-Chinese translation engine. "
        "Translate the user's English text into natural Simplified Chinese. "
        "Preserve Markdown syntax, code spans, code blocks, links, inline "
        "formatting, line breaks, and technical identifiers. "
        "Do not explain the translation. Return only the translated text.");
}

QString SelectionTranslator::normalizedResult(
    const QString& result)
{
    QString value = result.trimmed();
    if (value.startsWith(QStringLiteral("```"))
        && value.endsWith(QStringLiteral("```"))) {
        const int firstLine = value.indexOf(QLatin1Char('\n'));
        const int lastLine = value.lastIndexOf(QLatin1Char('\n'));
        if (firstLine >= 0 && lastLine > firstLine) {
            value = value.mid(
                firstLine + 1,
                lastLine - firstLine - 1).trimmed();
        }
    }
    if (value.startsWith(QStringLiteral("译文："))) {
        value.remove(0, 3);
    } else if (value.startsWith(QStringLiteral("翻译："))) {
        value.remove(0, 3);
    }
    return value.trimmed();
}

QString SelectionTranslator::cacheKey(
    const QString& source,
    const SelectionTranslationConfig& config) const
{
    return config.model.trimmed()
        + QChar(0x1f) + source;
}

} // namespace Nebula::Translation
