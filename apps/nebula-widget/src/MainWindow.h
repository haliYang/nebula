#pragma once

#include "nebula/settings/AppSettings.h"
#include "nebula/conversation/Conversation.h"

#include <QMainWindow>
#include <QPointer>
#include <QStringList>
#include <QVector>

class BackgroundWidget;
class ConversationStore;
class GraphicsChatView;
class GraphicsMessageItem;
class QmlChatFeedAdapter;
class QCloseEvent;
class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QQuickWidget;
class QScrollBar;
class QSplitter;
class QStackedWidget;
class QTimer;
class QToolButton;
class SettingsDialog;
class ThemeTransition;
class ProviderRuntime;
class MarkdownRuntime;

/**
 * @brief 应用主窗口和业务编排器。
 *
 * 负责连接会话模型、ChatClient、主题系统和图形消息区，并处理：
 * - 新建、切换、删除会话；
 * - 发送、流式接收、停止和重新生成；
 * - 分割侧栏、主题过渡、模型选择与状态图标。
 */
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(const QString& conversationFile = QString(),
                        QWidget* parent = nullptr);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEvent(const QByteArray& eventType, void* message,
                     qintptr* result) override;
#else
    bool nativeEvent(const QByteArray& eventType, void* message,
                     long* result) override;
#endif
#endif

private:
    /// 构建 QSplitter、侧栏、标题栏和输入区，不在此处加载会话数据。
    void buildUi();
    QWidget* createWindowChrome();
    /// 从 SVG 资源重新生成与当前主题色一致的标题栏和操作图标。
    void updateWindowChromeIcons();
    void toggleMaximized();
    void navigateHistory(int offset);
    void recordNavigation(const QString& conversationId);
    void updateNavigationButtons();
    QWidget* createSidebar();
    QWidget* createConversationPane();
    void loadData();
    void saveConversations();
    void ensureConversation();
    void createConversation();
    void deleteCurrentConversation();
    /// 为指定行打开确认框并删除；非当前会话删除后不需要重建消息场景。
    void deleteConversationAt(int index);
    void refreshSidebar();
    void renderConversation();
    void selectConversation(int row);
    void showSettings();
    void closeEmbeddedSettings(bool accepted);
    void applySettingsConfig(const AppConfig& config);
    void sendCurrentInput();
    void beginAssistantResponse();
    void regenerateLastResponse();
    void cancelCurrentRequest();
    bool ensureRequestConfig();
    void appendUserMessage(const QString& text);
    void updateModelCombo();
    void updateThemeUi();
    void updateMarkdownSurface();
    /// 当前是否使用 Widget 主窗口内的 QML 消息流。
    bool usesQmlMarkdown() const;
    void refreshQmlFeed();
    void updateQmlFeedMessage(int index, const ChatMessage& message,
                              bool streaming);
    /// 将网络层的高频 token 合并为固定帧率的 QML 完整消息更新。
    void flushQmlFeedUpdate();
    void onThemeChanged(const QString& themeId);
    void updateHeader();
    void updateInputHeight();
    void updateSendButtonState();
    void updateSpinnerIcon();
    void toggleSidebar();
    /// 同步当前请求状态到发送图标、输入框和历史列表。
    void setBusyUi(bool busy);
    void finishRequestUi(const QString& status);
    void onContentDelta(const QString& text);
    void onReasoningDelta(const QString& text);
    void onRequestCompleted(const QString& finishReason);
    void onRequestFailed(const QString& message);
    void onRequestCanceled();
    Conversation* currentConversation();
    const Conversation* currentConversation() const;
    ChatMessage* activeAssistantMessage();
    QString localModelLabel() const;

    AppConfig m_config;
    BackgroundWidget* m_backgroundRoot;
    ConversationStore* m_store;
    ProviderRuntime* m_client;
    MarkdownRuntime* m_markdownRuntime;
    ThemeTransition* m_transition;
    QVector<Conversation> m_conversations;
    int m_currentIndex = -1;
    int m_activeAssistantIndex = -1;
    QPointer<GraphicsMessageItem> m_activeAssistantCard;

    QWidget* m_sidebar;
    QWidget* m_windowBorderOverlay;
    QStackedWidget* m_workspaceStack;
    QWidget* m_chatWorkspace;
    SettingsDialog* m_settingsPage;
    QWidget* m_messageRow;
    QWidget* m_messageColumn;
    QScrollBar* m_messageScroll;
    QSplitter* m_splitter;
    QToolButton* m_sidebarToggle;
    QToolButton* m_backButton;
    QToolButton* m_forwardButton;
    QToolButton* m_minimizeButton;
    QToolButton* m_maximizeButton;
    QToolButton* m_closeButton;
    QListWidget* m_historyList;
    QLabel* m_brandMark;
    QLabel* m_brandStatus;
    QLabel* m_titleLabel;
    QLabel* m_subtitleLabel;
    QComboBox* m_modelCombo;
    QComboBox* m_themeCombo;
    QPushButton* m_newChatButton;
    QPushButton* m_settingsButton;
    QToolButton* m_sendButton;
    QTimer* m_spinnerTimer;
    QTimer* m_qmlFeedUpdateTimer;
    QPlainTextEdit* m_input;
    GraphicsChatView* m_chatView;
    QStackedWidget* m_markdownStack;
    QQuickWidget* m_qmlFeedView;
    QmlChatFeedAdapter* m_qmlFeedAdapter;

    bool m_historyGuard = false;
    bool m_modelGuard = false;
    bool m_themeGuard = false;
    bool m_sidebarCollapsed = false;
    bool m_closing = false;
    int m_pendingQmlIndex = -1;
    bool m_pendingQmlStreaming = false;
    ChatMessage m_pendingQmlMessage;
    int m_spinnerPhase = 0;
    int m_sidebarWidth = 264;
    QStringList m_viewHistory;
    int m_viewHistoryIndex = -1;
    bool m_viewHistoryGuard = false;
};



