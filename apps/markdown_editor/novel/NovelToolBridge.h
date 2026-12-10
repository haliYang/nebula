#pragma once

#include <nebula/chat/ChatTypes.h>
#include <nebula/novel/NovelProject.h>

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>

class NovelToolBridge final : public QObject
{
    Q_OBJECT

public:
    explicit NovelToolBridge(
        Nebula::Novel::Project* project,
        QObject* parent = nullptr);

    bool isAvailable() const;
    bool handles(const QString& name) const;
    QVector<ChatToolSpec> toolSpecs() const;
    ChatToolResult execute(
        const ChatToolCall& call,
        const QJsonObject& arguments);

private:
    ChatToolResult failure(
        const QString& toolCallId,
        const QString& message) const;
    ChatToolResult success(
        const QString& toolCallId,
        const QJsonObject& result) const;

    Nebula::Novel::Project* m_project = nullptr;
};
