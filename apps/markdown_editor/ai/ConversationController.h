#pragma once

#include <nebula/conversation/Conversation.h>
#include <nebula/conversation/ConversationStore.h>
#include <nebula/settings/AppSettings.h>

#include <QObject>
#include <QVector>

class ProviderRuntime;

enum class ConversationSendError {
    None,
    Busy,
    EmptyMessage,
    InvalidEndpoint,
    MissingApiKey,
    StartFailed
};

class ConversationController final : public QObject
{
    Q_OBJECT

public:
    explicit ConversationController(
        QString applicationDirectory,
        QString conversationFile,
        QObject* parent = nullptr);

    void setConfig(const AppConfig& config);
    const AppConfig& config() const;

    bool load(QString* error = nullptr);
    bool save(QString* error = nullptr);

    const QVector<Conversation>& conversations() const;
    int currentIndex() const;
    Conversation* current();
    const Conversation* current() const;
    Conversation* findById(const QString& id);
    const Conversation* findById(const QString& id) const;

    bool createConversation();
    bool selectConversation(int index);
    bool selectConversation(const QString& id);
    bool removeConversation(int index);

    bool send(
        const QString& text,
        ConversationSendError* error = nullptr);
    void cancel();
    bool isBusy() const;

signals:
    void conversationsChanged();
    void currentConversationChanged(int index);
    void contentChanged();
    void busyChanged(bool busy);
    void requestFinished(const QString& status);
    void errorOccurred(
        const QString& context, const QString& message);

private:
    void setBusy(bool busy);
    void finish(const QString& status);
    void appendDelta(
        void (ConversationController::*append)(const QString&),
        const QString& text);
    void appendContent(const QString& text);
    void appendReasoning(const QString& text);

    ProviderRuntime* m_client = nullptr;
    ConversationStore m_store;
    AppConfig m_config;
    QVector<Conversation> m_conversations;
    int m_currentIndex = -1;
    int m_assistantMessageIndex = -1;
    bool m_busy = false;
};
