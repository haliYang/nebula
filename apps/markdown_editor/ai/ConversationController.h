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
    void setSkillContext(const QString& context);
    void setMcpTools(const QVector<ChatToolSpec>& tools);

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
    bool continueAfterToolLimit();
    bool isToolLimitPaused() const;
    void submitToolResults(
        const QVector<ChatToolResult>& results);
    void cancel();
    bool isBusy() const;

signals:
    void conversationsChanged();
    void currentConversationChanged(int index);
    void contentChanged();
    void busyChanged(bool busy);
    void toolCallsRequested(const ChatToolCalls& calls);
    void toolRoundLimitReached(int completedRounds, int pendingCalls);
    void toolLimitStateChanged(bool paused);
    void requestFinished(const QString& status);
    void errorOccurred(
        const QString& context, const QString& message);

private:
    void setBusy(bool busy);
    bool startCurrentRequest();
    void finish(const QString& status);
    void appendDelta(
        void (ConversationController::*append)(const QString&),
        const QString& text);
    void appendContent(const QString& text);
    void appendReasoning(const QString& text);
    void pauseForToolLimit();
    void restoreToolLimitPause();

    ProviderRuntime* m_client = nullptr;
    ConversationStore m_store;
    AppConfig m_config;
    QString m_skillContext;
    QVector<ChatToolSpec> m_mcpTools;
    ChatToolCalls m_pendingToolCalls;
    QVector<Conversation> m_conversations;
    int m_currentIndex = -1;
    int m_assistantMessageIndex = -1;
    int m_toolRound = 0;
    int m_toolLimitContinuations = 0;
    bool m_busy = false;
    bool m_awaitingToolResults = false;
    bool m_toolLimitPaused = false;
};
