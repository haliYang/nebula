#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>
#include <QVector>

/**
 * @brief 会话中的消息角色。
 *
 * System 只用于运行时组装请求，通常不持久化到界面历史中；User 和
 * Assistant 是实际展示并发送给模型的消息。
 */
enum class ChatRole {
    System,
    User,
    Assistant,
    Tool
};

struct ChatToolCall {
    QString id;
    QString name;
    QString arguments;
};

using ChatToolCalls = QVector<ChatToolCall>;

struct ChatToolSpec {
    QString name;
    QString description;
    QJsonObject parameters;
};

struct ChatToolResult {
    QString toolCallId;
    QString content;
    bool error = false;
};

/**
 * @brief 一条可持久化的聊天消息。
 *
 * content 保存最终回答文本；reasoning 保存模型返回的思考过程；
 * error 标记本地错误消息，避免它在下一次请求中作为上下文发送给模型。
 */
struct ChatMessage {
    ChatRole role = ChatRole::User;
    QString content;
    QString reasoning;
    QString finishReason;
    ChatToolCalls toolCalls;
    QString toolCallId;
    bool error = false;
    QDateTime createdAt = QDateTime::currentDateTimeUtc();

    /// 转换为稳定的 JSON 格式，供会话文件持久化。
    QJsonObject toJson() const;
    /// 从旧版本或当前版本会话文件恢复消息。
    static ChatMessage fromJson(const QJsonObject& object);
    /// 返回 OpenAI Chat Completions 使用的角色名称。
    static QString roleName(ChatRole role);
    /// 解析角色名称；未知角色按 User 处理以保持向后兼容。
    static ChatRole roleFromName(const QString& name);
};

using ChatMessages = QVector<ChatMessage>;

Q_DECLARE_METATYPE(ChatToolCalls)
Q_DECLARE_METATYPE(ChatToolResult)


