#pragma once

#include "nebula/chat/ChatTypes.h"

#include <QAbstractListModel>
#include <QVariantList>
#include <QVector>

/**
 * @brief 为 QML ListView 提供消息角色和预转换 HTML。
 *
 * ChatMessage 不适合直接作为 QVariantList 高频更新。该模型在流式阶段只
 * 对当前助手消息发出 dataChanged，避免整段会话反复重建。
 */
class QmlMessageModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role {
        RoleName = Qt::UserRole + 1,
        Html,
        ReasoningHtml,
        Blocks,
        ReasoningBlocks,
        PlainContent,
        PlainReasoning,
        IsError,
        IsStreaming
    };
    Q_ENUM(Role)

    explicit QmlMessageModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setMessages(const ChatMessages& messages, int streamingIndex = -1);
    void updateMessage(int index, const ChatMessage& message,
                       bool streaming);
    void setStreamingIndex(int index);

private:
    struct Row {
        ChatMessage message;
        QString html;
        QString reasoningHtml;
        QVariantList blocks;
        QVariantList reasoningBlocks;
        bool streaming = false;
    };

    static QString safeHtml(const QString& markdown);

    QVector<Row> m_rows;
};

