#include "nebula/chat/ChatTypes.h"

#include <QJsonValue>

QJsonObject ChatMessage::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("role"), roleName(role));
    object.insert(QStringLiteral("content"), content);
    object.insert(QStringLiteral("createdAt"), createdAt.toString(Qt::ISODateWithMs));

    if (!reasoning.isEmpty()) {
        object.insert(QStringLiteral("reasoning"), reasoning);
    }
    if (!finishReason.isEmpty()) {
        object.insert(QStringLiteral("finishReason"), finishReason);
    }
    if (error) {
        object.insert(QStringLiteral("error"), true);
    }
    return object;
}

ChatMessage ChatMessage::fromJson(const QJsonObject& object)
{
    ChatMessage message;
    message.role = roleFromName(object.value(QStringLiteral("role")).toString());
    message.content = object.value(QStringLiteral("content")).toString();
    message.reasoning = object.value(QStringLiteral("reasoning")).toString();
    message.finishReason = object.value(QStringLiteral("finishReason")).toString();
    message.error = object.value(QStringLiteral("error")).toBool(false);

    const QDateTime created = QDateTime::fromString(
        object.value(QStringLiteral("createdAt")).toString(), Qt::ISODateWithMs);
    if (created.isValid()) {
        message.createdAt = created.toUTC();
    }
    return message;
}

QString ChatMessage::roleName(ChatRole role)
{
    switch (role) {
    case ChatRole::System:
        return QStringLiteral("system");
    case ChatRole::Assistant:
        return QStringLiteral("assistant");
    case ChatRole::User:
    default:
        return QStringLiteral("user");
    }
}

ChatRole ChatMessage::roleFromName(const QString& name)
{
    if (name == QStringLiteral("system")) {
        return ChatRole::System;
    }
    if (name == QStringLiteral("assistant")) {
        return ChatRole::Assistant;
    }
    return ChatRole::User;
}


