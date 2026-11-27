#pragma once

#include "nebula/chat/ChatTypes.h"

#include <QJsonObject>
#include <QString>

/**
 * @brief 一个会话及其全部消息。
 *
 * model/provider 记录该会话最后一次使用的配置；消息数组按时间正序保存，
 * 便于直接转换为模型请求和界面顺序。
 */
struct Conversation {
    QString id;
    QString title;
    QString provider;
    QString model;
    QDateTime createdAt;
    QDateTime updatedAt;
    ChatMessages messages;

    /// 创建带 UUID 和当前时间的新会话。
    static Conversation create(const QString& provider, const QString& model);
    /// 从会话文件恢复；缺失 UUID 时会自动补一个。
    static Conversation fromJson(const QJsonObject& object);
    /// 序列化会话及全部消息。
    QJsonObject toJson() const;

    /// 更新最后修改时间，用于历史排序和侧栏时间展示。
    void touch();
    /// 从第一条用户消息生成紧凑标题，并剥离常见 Markdown 标记。
    void updateTitleFromFirstMessage();
    /// 判断是否还没有任何消息。
    bool isEmpty() const;
};


