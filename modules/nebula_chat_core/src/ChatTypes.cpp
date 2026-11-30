#include "nebula/chat/ChatTypes.h"

#include <QJsonArray>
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
    if (!toolCalls.isEmpty()) {
        QJsonArray calls;
        for (const ChatToolCall& call : toolCalls) {
            QJsonObject function;
            function.insert(QStringLiteral("name"), call.name);
            function.insert(
                QStringLiteral("arguments"), call.arguments);
            QJsonObject value;
            value.insert(QStringLiteral("id"), call.id);
            value.insert(
                QStringLiteral("type"), QStringLiteral("function"));
            value.insert(QStringLiteral("function"), function);
            calls.append(value);
        }
        object.insert(QStringLiteral("toolCalls"), calls);
    }
    if (!toolCallId.isEmpty()) {
        object.insert(QStringLiteral("toolCallId"), toolCallId);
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
    message.toolCallId =
        object.value(QStringLiteral("toolCallId")).toString();
    for (const QJsonValue& value :
         object.value(QStringLiteral("toolCalls")).toArray()) {
        const QJsonObject callObject = value.toObject();
        ChatToolCall call;
        call.id = callObject.value(QStringLiteral("id")).toString();
        const QJsonObject function =
            callObject.value(QStringLiteral("function")).toObject();
        call.name =
            function.value(QStringLiteral("name")).toString();
        call.arguments =
            function.value(QStringLiteral("arguments")).toString();
        if (!call.id.isEmpty() && !call.name.isEmpty()) {
            message.toolCalls.append(call);
        }
    }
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
    case ChatRole::Tool:
        return QStringLiteral("tool");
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
    if (name == QStringLiteral("tool")) {
        return ChatRole::Tool;
    }
    return ChatRole::User;
}


