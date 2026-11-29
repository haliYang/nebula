#pragma once

#include "nebula/settings/AppSettings.h"
#include "nebula/conversation/Conversation.h"

#include <QColor>
#include <QObject>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

class ConversationStore;
class QmlMessageModel;
class QAbstractListModel;
class QQuickWindow;
class QTimer;
class ProviderRuntime;
class MarkdownRuntime;

/**
 * @brief QML 前端复用的会话、请求和主题控制器。
 *
 * QML 只负责视觉与交互，持久化、网络、SSE、上下文组装和主题读取全部
 * 复用 Widget 版本使用的核心模块，两个前端因此共享同一份用户数据。
 */
class QmlChatController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject* messagesModel READ messagesModel CONSTANT)
    Q_PROPERTY(QVariantList conversations READ conversations NOTIFY conversationsChanged)
    Q_PROPERTY(int currentConversationIndex READ currentConversationIndex NOTIFY currentChanged)
    Q_PROPERTY(QString currentTitle READ currentTitle NOTIFY currentChanged)
    Q_PROPERTY(QString currentProvider READ currentProvider NOTIFY currentChanged)
    Q_PROPERTY(QString currentModel READ currentModel NOTIFY currentChanged)
    Q_PROPERTY(QStringList modelChoices READ modelChoices NOTIFY currentChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString statusMessage READ statusMessage NOTIFY statusMessageChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(int messageRevision READ messageRevision NOTIFY messageRevisionChanged)
    Q_PROPERTY(int messageCount READ messageCount NOTIFY messageRevisionChanged)
    Q_PROPERTY(QVariantMap themeColors READ themeColors NOTIFY themeChanged)
    Q_PROPERTY(QVariantList themes READ themes NOTIFY themeChanged)
    Q_PROPERTY(QString currentThemeId READ currentThemeId NOTIFY themeChanged)
    Q_PROPERTY(QString backgroundImageSource READ backgroundImageSource NOTIFY themeChanged)
    Q_PROPERTY(bool hasBackgroundImage READ hasBackgroundImage NOTIFY themeChanged)
    Q_PROPERTY(qreal backgroundImageOpacity READ backgroundImageOpacity NOTIFY themeChanged)
    Q_PROPERTY(qreal panelOpacity READ panelOpacity NOTIFY themeChanged)
    Q_PROPERTY(QString backgroundImageFit READ backgroundImageFit NOTIFY themeChanged)
    Q_PROPERTY(QString sansFamily READ sansFamily NOTIFY themeChanged)
    Q_PROPERTY(QString monoFamily READ monoFamily NOTIFY themeChanged)
    Q_PROPERTY(int bodyPointSize READ bodyPointSize NOTIFY themeChanged)
    Q_PROPERTY(int codePointSize READ codePointSize NOTIFY themeChanged)
    Q_PROPERTY(int markdownBodyPixelSize READ markdownBodyPixelSize NOTIFY themeChanged)
    Q_PROPERTY(int markdownCodePixelSize READ markdownCodePixelSize NOTIFY themeChanged)
    Q_PROPERTY(int radiusCard READ radiusCard NOTIFY themeChanged)

public:
    explicit QmlChatController(
        const QString& conversationFile = QString(),
        QObject* parent = nullptr);
    ~QmlChatController() override;

    QObject* messagesModel() const;
    QVariantList conversations() const;
    int currentConversationIndex() const;
    QString currentTitle() const;
    QString currentProvider() const;
    QString currentModel() const;
    QStringList modelChoices() const;
    bool busy() const;
    QString statusMessage() const;
    QString errorMessage() const;
    int messageRevision() const;
    int messageCount() const;

    QVariantMap themeColors() const;
    QVariantList themes() const;
    QString currentThemeId() const;
    QString backgroundImageSource() const;
    bool hasBackgroundImage() const;
    qreal backgroundImageOpacity() const;
    qreal panelOpacity() const;
    QString backgroundImageFit() const;
    QString sansFamily() const;
    QString monoFamily() const;
    int bodyPointSize() const;
    int codePointSize() const;
    int markdownBodyPixelSize() const;
    int markdownCodePixelSize() const;
    int radiusCard() const;

    Q_INVOKABLE void newConversation();
    Q_INVOKABLE void selectConversation(int index);
    Q_INVOKABLE void deleteConversation(int index);
    Q_INVOKABLE void sendMessage(const QString& text);
    Q_INVOKABLE void regenerateLastResponse();
    Q_INVOKABLE void cancelRequest();
    Q_INVOKABLE void selectModel(const QString& model);
    Q_INVOKABLE void selectTheme(const QString& themeId);
    void requestThemeSwitchPreview(const QString& themeId);
    void setThemeSnapshotWindow(QQuickWindow* window);
    Q_INVOKABLE QString captureThemeSnapshot();
    Q_INVOKABLE void copyText(const QString& text);
    Q_INVOKABLE void openExternalLink(const QString& url);
    Q_INVOKABLE QVariantMap settings() const;
    Q_INVOKABLE QVariantList providers() const;
    Q_INVOKABLE bool applySettings(const QVariantMap& values);
    Q_INVOKABLE void openSettingsDialog();
    Q_INVOKABLE void clearError();
    Q_INVOKABLE void saveNow();

signals:
    void conversationsChanged();
    void currentChanged();
    void busyChanged();
    void statusMessageChanged();
    void errorMessageChanged();
    void messageRevisionChanged();
    void themeChanged();
    void themeSwitchPreviewRequested(const QString& themeId);
    void settingsRequested(const QString& message);

private:
    Conversation* currentConversation();
    const Conversation* currentConversation() const;
    ChatMessage* activeAssistantMessage();
    void loadData();
    void saveConversations();
    void ensureConversation();
    void reorderCurrentConversation();
    void refreshAll();
    void refreshConversations();
    void refreshMessages(bool resetModel = false);
    void setBusy(bool busy, const QString& status = QString());
    void finishRequest(const QString& status);
    bool ensureRequestConfig();
    void appendLocalError(const QString& message);
    void onContentDelta(const QString& text);
    void onReasoningDelta(const QString& text);
    void scheduleStreamingMessageUpdate();
    void flushStreamingMessageUpdate();
    void onRequestCompleted(const QString& finishReason);
    void onRequestFailed(const QString& message);
    void onRequestCanceled();

    AppConfig m_config;
    ConversationStore* m_store;
    ProviderRuntime* m_client;
    MarkdownRuntime* m_markdownRuntime;
    QmlMessageModel* m_messageModel;
    QTimer* m_streamUpdateTimer;
    QVector<Conversation> m_conversations;
    int m_currentIndex = -1;
    int m_activeAssistantIndex = -1;
    bool m_busy = false;
    QString m_statusMessage = QStringLiteral("就绪");
    QString m_errorMessage;
    int m_messageRevision = 0;
    bool m_streamUpdatePending = false;
    QQuickWindow* m_themeSnapshotWindow = nullptr;
    QString m_themeSnapshotPath;
};


