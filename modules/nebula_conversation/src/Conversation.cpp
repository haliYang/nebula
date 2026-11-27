#include "nebula/conversation/Conversation.h"

#include <QJsonArray>
#include <QRegularExpression>
#include <QUuid>

namespace {
QString compactTitle(const QString& text)
{
    // 标题只取首行并移除常见 Markdown 装饰，避免侧栏出现过长的语法字符。
    QString title = text.trimmed();
    const int firstLine = title.indexOf(QLatin1Char('\n'));
    if (firstLine >= 0) {
        title = title.left(firstLine);
    }
    title.remove(QRegularExpression(QStringLiteral("[`*_#>~]+")));
    title = title.simplified();
    if (title.size() > 34) {
        title = title.left(33) + QChar(0x2026);
    }
    return title;
}
}

Conversation Conversation::create(const QString& providerName, const QString& modelName)
{
    Conversation conversation;
    conversation.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    conversation.provider = providerName;
    conversation.model = modelName;
    conversation.createdAt = QDateTime::currentDateTimeUtc();
    conversation.updatedAt = conversation.createdAt;
    return conversation;
}

Conversation Conversation::fromJson(const QJsonObject& object)
{
    Conversation conversation;
    conversation.id = object.value(QStringLiteral("id")).toString();
    if (conversation.id.isEmpty()) {
        conversation.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    }

    conversation.title = object.value(QStringLiteral("title")).toString();
    conversation.provider = object.value(QStringLiteral("provider")).toString();
    conversation.model = object.value(QStringLiteral("model")).toString();
    conversation.createdAt = QDateTime::fromString(
        object.value(QStringLiteral("createdAt")).toString(), Qt::ISODateWithMs);
    conversation.updatedAt = QDateTime::fromString(
        object.value(QStringLiteral("updatedAt")).toString(), Qt::ISODateWithMs);

    if (!conversation.createdAt.isValid()) {
        conversation.createdAt = QDateTime::currentDateTimeUtc();
    }
    if (!conversation.updatedAt.isValid()) {
        conversation.updatedAt = conversation.createdAt;
    }

    const QJsonArray messages = object.value(QStringLiteral("messages")).toArray();
    // 消息按文件顺序追加，保证重新打开后上下文和界面顺序一致。
    conversation.messages.reserve(messages.size());
    for (const QJsonValue& value : messages) {
        if (value.isObject()) {
            conversation.messages.append(ChatMessage::fromJson(value.toObject()));
        }
    }
    conversation.updateTitleFromFirstMessage();
    return conversation;
}

QJsonObject Conversation::toJson() const
{
    QJsonArray messageArray;
    for (const ChatMessage& message : messages) {
        messageArray.append(message.toJson());
    }

    QJsonObject object;
    object.insert(QStringLiteral("id"), id);
    object.insert(QStringLiteral("title"), title);
    object.insert(QStringLiteral("provider"), provider);
    object.insert(QStringLiteral("model"), model);
    object.insert(QStringLiteral("createdAt"), createdAt.toString(Qt::ISODateWithMs));
    object.insert(QStringLiteral("updatedAt"), updatedAt.toString(Qt::ISODateWithMs));
    object.insert(QStringLiteral("messages"), messageArray);
    return object;
}

void Conversation::touch()
{
    updatedAt = QDateTime::currentDateTimeUtc();
}

void Conversation::updateTitleFromFirstMessage()
{
    for (const ChatMessage& message : messages) {
        if (message.role == ChatRole::User && !message.content.trimmed().isEmpty()) {
            title = compactTitle(message.content);
            return;
        }
    }
    if (title.isEmpty()) {
        title = QStringLiteral("新对话");
    }
}

bool Conversation::isEmpty() const
{
    return messages.isEmpty();
}


