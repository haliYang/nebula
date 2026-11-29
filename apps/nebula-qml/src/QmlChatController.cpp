#include "QmlChatController.h"

#include "nebula/conversation/ConversationStore.h"
#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/markdown/MarkdownRuntime.h"
#include "nebula/provider/ProviderRuntime.h"
#include "QmlMessageModel.h"
#include "nebula/theme/widget/DesignThemeManager.h"
#include "nebula/settings/widget/SettingsDialog.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <algorithm>

namespace {
int tokenPixelSize(const QString& value, int fallback)
{
    QString copy = value;
    copy.remove(QStringLiteral("px"), Qt::CaseInsensitive);
    bool ok = false;
    const int pixels = copy.trimmed().toInt(&ok);
    return ok ? pixels : fallback;
}

int tokenPointSize(const QString& value, int fallback)
{
    QString copy = value;
    copy.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool ok = false;
    const int points = copy.trimmed().toInt(&ok);
    return ok ? points : fallback;
}

int pointTokenToPixels(const QString& value, int fallbackPixels)
{
    const int fallbackPoints = qMax(1, qRound(fallbackPixels * 0.75));
    const int points = tokenPointSize(value, fallbackPoints);
    return qMax(1, qRound(points * 4.0 / 3.0));
}
}

QmlChatController::QmlChatController(
    const QString& conversationFile, QObject* parent)
    : QObject(parent)
    , m_store(new ConversationStore(conversationFile))
    , m_client(new ProviderRuntime(
          QCoreApplication::applicationDirPath(), this))
    , m_markdownRuntime(new MarkdownRuntime(
          QCoreApplication::applicationDirPath(), this))
    , m_messageModel(new QmlMessageModel(this))
    , m_streamUpdateTimer(new QTimer(this))
{
    // 独立 QML 前端也使用同样的合帧策略。QmlMarkdownBlocks 每次更新都要
    // 重建完整块模型，逐 token 渲染会让长回答持续占满 GUI 线程。
    m_streamUpdateTimer->setSingleShot(true);
    m_streamUpdateTimer->setInterval(50);
    connect(m_streamUpdateTimer, &QTimer::timeout,
        this, &QmlChatController::flushStreamingMessageUpdate);

    connect(m_client, &ProviderRuntime::contentDelta,
            this, &QmlChatController::onContentDelta);
    connect(m_client, &ProviderRuntime::reasoningDelta,
            this, &QmlChatController::onReasoningDelta);
    connect(m_client, &ProviderRuntime::completed,
            this, &QmlChatController::onRequestCompleted);
    connect(m_client, &ProviderRuntime::failed,
            this, &QmlChatController::onRequestFailed);
    connect(m_client, &ProviderRuntime::canceled,
            this, &QmlChatController::onRequestCanceled);
    connect(DesignThemeManager::instance(),
        &DesignThemeManager::themeChanged,
        this, [this](const QString&) {
            // 代码语法颜色来自当前主题，主题切换后重建消息块。
            refreshMessages(true);
            emit themeChanged();
        });
    loadData();
}

QmlChatController::~QmlChatController()
{
    if (!m_themeSnapshotPath.isEmpty()) {
        QFile::remove(m_themeSnapshotPath);
    }
}

QObject* QmlChatController::messagesModel() const
{
    return m_messageModel;
}

QVariantList QmlChatController::conversations() const
{
    QVariantList result;
    for (int index = 0; index < m_conversations.size(); ++index) {
        const Conversation& conversation = m_conversations.at(index);
        QVariantMap item;
        item.insert(QStringLiteral("id"), conversation.id);
        item.insert(QStringLiteral("title"),
                    conversation.title.isEmpty()
                        ? QStringLiteral("新对话") : conversation.title);
        item.insert(QStringLiteral("subtitle"),
                    QStringLiteral("%1 · %2")
                        .arg(conversation.model,
                             conversation.updatedAt.toLocalTime()
                                 .toString(QStringLiteral("MM-dd HH:mm"))));
        item.insert(QStringLiteral("active"), index == m_currentIndex);
        result.append(item);
    }
    return result;
}

int QmlChatController::currentConversationIndex() const
{
    return m_currentIndex;
}

QString QmlChatController::currentTitle() const
{
    const Conversation* conversation = currentConversation();
    return !conversation || conversation->title.isEmpty()
        ? QStringLiteral("新对话") : conversation->title;
}

QString QmlChatController::currentProvider() const
{
    const Conversation* conversation = currentConversation();
    return conversation
        ? AppPresets::providerLabel(conversation->provider) : QString();
}

QString QmlChatController::currentModel() const
{
    const Conversation* conversation = currentConversation();
    return conversation ? conversation->model : m_config.model;
}

QStringList QmlChatController::modelChoices() const
{
    const Conversation* conversation = currentConversation();
    const QString provider = conversation
        ? conversation->provider : m_config.provider;
    const QString selected = conversation
        ? conversation->model : m_config.model;
    QStringList result = AppPresets::suggestedModels(provider);
    if (!selected.isEmpty() && !result.contains(selected)) {
        result.prepend(selected);
    }
    return result;
}

bool QmlChatController::busy() const
{
    return m_busy;
}

QString QmlChatController::statusMessage() const
{
    return m_statusMessage;
}

QString QmlChatController::errorMessage() const
{
    return m_errorMessage;
}

int QmlChatController::messageRevision() const
{
    return m_messageRevision;
}

int QmlChatController::messageCount() const
{
    const Conversation* conversation = currentConversation();
    return conversation ? conversation->messages.size() : 0;
}

QVariantMap QmlChatController::themeColors() const
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    QVariantMap colors;
    const QStringList names = {
        QStringLiteral("appBackground"), QStringLiteral("appSidebar"),
        QStringLiteral("appSurface"), QStringLiteral("appSurfaceRaised"),
        QStringLiteral("appText"), QStringLiteral("appTextMuted"),
        QStringLiteral("appTextFaint"), QStringLiteral("appBorder"),
        QStringLiteral("appBorderStrong"), QStringLiteral("appAccent"),
        QStringLiteral("appAccentHover"), QStringLiteral("appAccentText"),
        QStringLiteral("appUserSurface"), QStringLiteral("appUserBorder"),
        QStringLiteral("appInput"), QStringLiteral("appHover"),
        QStringLiteral("appSelected"), QStringLiteral("appSelection"),
        QStringLiteral("appCodeSurface"),
        QStringLiteral("appCodeText"), QStringLiteral("appError"),
        QStringLiteral("appErrorSurface"), QStringLiteral("appSuccess"),
        QStringLiteral("appSuccessSurface"), QStringLiteral("appScrollbar")
    };
    for (const QString& name : names) {
        colors.insert(name, theme->color(name));
    }
    return colors;
}

QVariantList QmlChatController::themes() const
{
    QVariantList result;
    for (const UiThemeDefinition& theme : DesignThemeManager::instance()->themes()) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), theme.id);
        item.insert(QStringLiteral("name"), theme.name);
        item.insert(QStringLiteral("description"), theme.description);
        item.insert(QStringLiteral("custom"), theme.custom);
        result.append(item);
    }
    return result;
}

QString QmlChatController::currentThemeId() const
{
    return DesignThemeManager::instance()->currentThemeId();
}

QString QmlChatController::backgroundImageSource() const
{
    const QString path = DesignThemeManager::instance()->backgroundImagePath();
    if (path.isEmpty()) {
        return QString();
    }
    if (path.startsWith(QStringLiteral(":/"))) {
        return QStringLiteral("qrc") + path;
    }
    return QUrl::fromLocalFile(path).toString();
}

bool QmlChatController::hasBackgroundImage() const
{
    return DesignThemeManager::instance()->hasBackgroundImage();
}

qreal QmlChatController::backgroundImageOpacity() const
{
    return DesignThemeManager::instance()->backgroundImageOpacity() / 100.0;
}

qreal QmlChatController::panelOpacity() const
{
    return DesignThemeManager::instance()->panelOpacity() / 100.0;
}

QString QmlChatController::backgroundImageFit() const
{
    return DesignThemeManager::instance()->backgroundImageFit();
}

QString QmlChatController::sansFamily() const
{
    return DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
}

QString QmlChatController::monoFamily() const
{
    return DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"));
}

int QmlChatController::bodyPointSize() const
{
    return tokenPointSize(DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.sizeBody"), QStringLiteral("10pt")), 10);
}

int QmlChatController::codePointSize() const
{
    return tokenPointSize(DesignThemeManager::instance()->stringValue(
        QStringLiteral("typography.sizeCode"), QStringLiteral("10pt")), 10);
}

int QmlChatController::markdownBodyPixelSize() const
{
    return pointTokenToPixels(
        DesignThemeManager::instance()->stringValue(
            QStringLiteral("typography.sizeBody"),
            QStringLiteral("10pt")),
        14);
}

int QmlChatController::markdownCodePixelSize() const
{
    return pointTokenToPixels(
        DesignThemeManager::instance()->stringValue(
            QStringLiteral("typography.sizeCode"),
            QStringLiteral("10pt")),
        13);
}

int QmlChatController::radiusCard() const
{
    return tokenPixelSize(DesignThemeManager::instance()->stringValue(
        QStringLiteral("dimension.radiusCard"), QStringLiteral("14px")), 14);
}

void QmlChatController::newConversation()
{
    if (m_busy) {
        return;
    }
    m_conversations.prepend(
        Conversation::create(m_config.provider, m_config.model));
    m_currentIndex = 0;
    m_activeAssistantIndex = -1;
    saveConversations();
    refreshAll();
}

void QmlChatController::selectConversation(int index)
{
    if (m_busy || index < 0 || index >= m_conversations.size()
        || index == m_currentIndex) {
        return;
    }
    m_currentIndex = index;
    m_activeAssistantIndex = -1;
    refreshAll();
}

void QmlChatController::deleteConversation(int index)
{
    if (m_busy || index < 0 || index >= m_conversations.size()) {
        return;
    }
    m_conversations.removeAt(index);
    if (m_conversations.isEmpty()) {
        m_conversations.append(
            Conversation::create(m_config.provider, m_config.model));
        m_currentIndex = 0;
    } else if (m_currentIndex == index) {
        m_currentIndex = qMin(index, m_conversations.size() - 1);
    } else if (m_currentIndex > index) {
        --m_currentIndex;
    }
    saveConversations();
    refreshAll();
}

void QmlChatController::sendMessage(const QString& text)
{
    const QString prompt = text.trimmed();
    if (prompt.isEmpty() || m_busy || !ensureRequestConfig()) {
        return;
    }
    clearError();

    ensureConversation();
    Conversation* conversation = currentConversation();

    ChatMessage user;
    user.role = ChatRole::User;
    user.content = prompt;
    conversation->messages.append(user);
    conversation->touch();
    conversation->updateTitleFromFirstMessage();
    // 请求历史必须包含刚追加的用户消息，但不能包含随后创建的助手占位。
    ChatMessages requestMessages = conversation->messages;
    reorderCurrentConversation();

    conversation = currentConversation();
    m_activeAssistantIndex = conversation->messages.size();
    ChatMessage assistant;
    assistant.role = ChatRole::Assistant;
    conversation->messages.append(assistant);
    conversation->provider = m_config.provider;
    conversation->model = currentModel().isEmpty()
        ? m_config.model : currentModel();
    m_config.model = conversation->model;
    saveAppConfig(m_config);
    saveConversations();
    refreshAll();

    ChatRequest request;
    request.endpoint = normalizedChatEndpoint(m_config.endpoint);
    request.apiKey = m_config.provider == QStringLiteral("ollama")
        ? QString() : effectiveApiKey(m_config);
    request.model = conversation->model;
    request.systemPrompt = m_config.systemPrompt;
    request.messages = requestMessages;
    request.stream = m_config.stream;
    request.temperature = m_config.temperature;
    request.maxTokens = m_config.maxTokens;

    setBusy(true, QStringLiteral("正在思考"));
    if (!m_client->send(request)) {
        onRequestFailed(QStringLiteral("无法启动请求。"));
    }
}

void QmlChatController::regenerateLastResponse()
{
    if (m_busy || !ensureRequestConfig()) {
        return;
    }
    Conversation* conversation = currentConversation();
    if (!conversation) {
        return;
    }
    int lastUser = -1;
    for (int index = conversation->messages.size() - 1; index >= 0; --index) {
        if (conversation->messages.at(index).role == ChatRole::User) {
            lastUser = index;
            break;
        }
    }
    if (lastUser < 0) {
        return;
    }
    while (conversation->messages.size() > lastUser + 1) {
        conversation->messages.removeLast();
    }

    ChatMessages requestMessages = conversation->messages;
    m_activeAssistantIndex = conversation->messages.size();
    ChatMessage assistant;
    assistant.role = ChatRole::Assistant;
    conversation->messages.append(assistant);
    saveConversations();
    refreshAll();

    ChatRequest request;
    request.endpoint = normalizedChatEndpoint(m_config.endpoint);
    request.apiKey = m_config.provider == QStringLiteral("ollama")
        ? QString() : effectiveApiKey(m_config);
    request.model = conversation->model;
    request.systemPrompt = m_config.systemPrompt;
    request.messages = requestMessages;
    request.stream = m_config.stream;
    request.temperature = m_config.temperature;
    request.maxTokens = m_config.maxTokens;
    setBusy(true, QStringLiteral("正在重新生成"));
    if (!m_client->send(request)) {
        onRequestFailed(QStringLiteral("无法启动请求。"));
    }
}

void QmlChatController::cancelRequest()
{
    if (m_client->isBusy()) {
        m_client->cancel();
        setBusy(true, QStringLiteral("正在停止"));
    }
}

void QmlChatController::selectModel(const QString& model)
{
    if (m_busy || model.trimmed().isEmpty()) {
        return;
    }
    m_config.model = model.trimmed();
    if (Conversation* conversation = currentConversation()) {
        conversation->model = m_config.model;
        conversation->touch();
    }
    saveAppConfig(m_config);
    saveConversations();
    refreshConversations();
    emit currentChanged();
}

void QmlChatController::selectTheme(const QString& themeId)
{
    DesignThemeManager::instance()->selectTheme(themeId);
}

void QmlChatController::requestThemeSwitchPreview(const QString& themeId)
{
    emit themeSwitchPreviewRequested(themeId);
}

void QmlChatController::setThemeSnapshotWindow(QQuickWindow* window)
{
    m_themeSnapshotWindow = window;
}

QString QmlChatController::captureThemeSnapshot()
{
    if (!m_themeSnapshotWindow) {
        return QString();
    }
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::CacheLocation);
    if (!QDir().mkpath(directory)) {
        return QString();
    }
    if (!m_themeSnapshotPath.isEmpty()) {
        QFile::remove(m_themeSnapshotPath);
    }
    m_themeSnapshotPath = QDir(directory).filePath(QStringLiteral(
        "qml-theme-snapshot-%1.png")
        .arg(QDateTime::currentMSecsSinceEpoch()));
    const QImage snapshot = m_themeSnapshotWindow->grabWindow();
    if (snapshot.isNull() || !snapshot.save(m_themeSnapshotPath, "PNG")) {
        m_themeSnapshotPath.clear();
        return QString();
    }
    return QUrl::fromLocalFile(m_themeSnapshotPath).toString();
}

void QmlChatController::copyText(const QString& text)
{
    QApplication::clipboard()->setText(text);
}

void QmlChatController::openExternalLink(const QString& link)
{
    const QUrl url(link);
    if (url.scheme() == QStringLiteral("http")
        || url.scheme() == QStringLiteral("https")) {
        QDesktopServices::openUrl(url);
    }
}

QVariantMap QmlChatController::settings() const
{
    QVariantMap result;
    result.insert(QStringLiteral("provider"), m_config.provider);
    result.insert(QStringLiteral("endpoint"), m_config.endpoint.toString());
    result.insert(QStringLiteral("model"), m_config.model);
    result.insert(QStringLiteral("apiKey"), m_config.apiKey);
    result.insert(QStringLiteral("rememberApiKey"), m_config.rememberApiKey);
    result.insert(QStringLiteral("systemPrompt"), m_config.systemPrompt);
    result.insert(QStringLiteral("stream"), m_config.stream);
    result.insert(QStringLiteral("temperature"), m_config.temperature);
    result.insert(QStringLiteral("maxTokens"), m_config.maxTokens);
    result.insert(QStringLiteral("markdownRenderer"), m_config.markdownRenderer);
    return result;
}

QVariantList QmlChatController::providers() const
{
    QVariantList result;
    for (const QString& id : AppPresets::providerIds()) {
        QVariantMap item;
        item.insert(QStringLiteral("id"), id);
        item.insert(QStringLiteral("name"), AppPresets::providerLabel(id));
        result.append(item);
    }
    return result;
}

bool QmlChatController::applySettings(const QVariantMap& values)
{
    const QUrl endpoint(values.value(QStringLiteral("endpoint")).toString());
    if (!endpoint.isValid() || endpoint.host().isEmpty()
        || (endpoint.scheme() != QStringLiteral("http")
            && endpoint.scheme() != QStringLiteral("https"))) {
        m_errorMessage = QStringLiteral("请输入有效的 HTTP/HTTPS 接口地址。");
        emit errorMessageChanged();
        return false;
    }
    const QString model = values.value(QStringLiteral("model"))
        .toString().trimmed();
    if (model.isEmpty()) {
        m_errorMessage = QStringLiteral("模型名称不能为空。");
        emit errorMessageChanged();
        return false;
    }

    m_config.provider = values.value(QStringLiteral("provider"),
        m_config.provider).toString();
    m_config.endpoint = normalizedChatEndpoint(endpoint);
    m_config.model = model;
    m_config.apiKey = values.value(QStringLiteral("apiKey")).toString().trimmed();
    m_config.rememberApiKey =
        values.value(QStringLiteral("rememberApiKey")).toBool();
    m_config.systemPrompt =
        values.value(QStringLiteral("systemPrompt")).toString();
    m_config.stream = values.value(QStringLiteral("stream"), true).toBool();
    m_config.temperature =
        values.value(QStringLiteral("temperature"), 0.7).toDouble();
    m_config.maxTokens =
        values.value(QStringLiteral("maxTokens"), 4096).toInt();
    m_config.markdownRenderer =
        values.value(QStringLiteral("markdownRenderer"),
                     QStringLiteral("md4c")).toString();
    saveAppConfig(m_config);
    MarkdownRenderer::setActiveBackend(
        MarkdownRenderer::backendFromId(m_config.markdownRenderer));
    if (Conversation* conversation = currentConversation()) {
        conversation->provider = m_config.provider;
        conversation->model = m_config.model;
        conversation->touch();
    }
    clearError();
    saveConversations();
    refreshAll();
    return true;
}

void QmlChatController::openSettingsDialog()
{
    if (m_busy) {
        return;
    }
    SettingsDialog dialog(m_config);
    if (dialog.exec() != QDialog::Accepted) {
        // 主题编辑操作会在对话框中立即应用，因此即使取消配置页，
        // QML 仍会通过 themeChanged 更新已经选择的主题。
        return;
    }

    m_config = dialog.config();
    saveAppConfig(m_config);
    MarkdownRenderer::setActiveBackend(
        MarkdownRenderer::backendFromId(m_config.markdownRenderer));
    if (Conversation* conversation = currentConversation()) {
        conversation->provider = m_config.provider;
        conversation->model = m_config.model;
        conversation->touch();
    }
    clearError();
    saveConversations();
    refreshAll();
}

void QmlChatController::clearError()
{
    if (m_errorMessage.isEmpty()) {
        return;
    }
    m_errorMessage.clear();
    emit errorMessageChanged();
}

void QmlChatController::saveNow()
{
    saveConversations();
}

Conversation* QmlChatController::currentConversation()
{
    return m_currentIndex >= 0 && m_currentIndex < m_conversations.size()
        ? &m_conversations[m_currentIndex] : nullptr;
}

const Conversation* QmlChatController::currentConversation() const
{
    return m_currentIndex >= 0 && m_currentIndex < m_conversations.size()
        ? &m_conversations.at(m_currentIndex) : nullptr;
}

ChatMessage* QmlChatController::activeAssistantMessage()
{
    Conversation* conversation = currentConversation();
    if (!conversation || m_activeAssistantIndex < 0
        || m_activeAssistantIndex >= conversation->messages.size()) {
        return nullptr;
    }
    ChatMessage& message = conversation->messages[m_activeAssistantIndex];
    return message.role == ChatRole::Assistant ? &message : nullptr;
}

void QmlChatController::loadData()
{
    m_config = loadAppConfig();
    MarkdownRenderer::setActiveBackend(
        MarkdownRenderer::backendFromId(m_config.markdownRenderer));
    QString error;
    if (!m_store->load(&m_conversations, &error)) {
        m_errorMessage = error;
        emit errorMessageChanged();
    }
    for (Conversation& conversation : m_conversations) {
        if (conversation.provider.isEmpty()) {
            conversation.provider = m_config.provider;
        }
        if (conversation.model.isEmpty()) {
            conversation.model = m_config.model;
        }
    }
    std::sort(m_conversations.begin(), m_conversations.end(),
        [](const Conversation& left, const Conversation& right) {
            return left.updatedAt > right.updatedAt;
        });
    if (m_conversations.isEmpty()) {
        m_conversations.append(
            Conversation::create(m_config.provider, m_config.model));
    }
    m_currentIndex = 0;
    refreshAll();
}

void QmlChatController::saveConversations()
{
    QString error;
    if (!m_store->save(m_conversations, &error)) {
        m_errorMessage = error;
        emit errorMessageChanged();
    }
}

void QmlChatController::ensureConversation()
{
    if (m_conversations.isEmpty()) {
        m_conversations.append(
            Conversation::create(m_config.provider, m_config.model));
        m_currentIndex = 0;
    }
    if (m_currentIndex < 0 || m_currentIndex >= m_conversations.size()) {
        m_currentIndex = m_conversations.size() - 1;
    }
}

void QmlChatController::reorderCurrentConversation()
{
    if (m_currentIndex <= 0 || m_currentIndex >= m_conversations.size()) {
        return;
    }
    const Conversation active = m_conversations.at(m_currentIndex);
    m_conversations.removeAt(m_currentIndex);
    m_conversations.prepend(active);
    m_currentIndex = 0;
}

void QmlChatController::refreshAll()
{
    refreshConversations();
    refreshMessages(true);
    emit currentChanged();
}

void QmlChatController::refreshConversations()
{
    emit conversationsChanged();
}

void QmlChatController::refreshMessages(bool resetModel)
{
    const Conversation* conversation = currentConversation();
    if (resetModel || !conversation) {
        m_messageModel->setMessages(
            conversation ? conversation->messages : ChatMessages(),
            m_activeAssistantIndex);
    } else {
        m_messageModel->setStreamingIndex(m_activeAssistantIndex);
    }
    ++m_messageRevision;
    emit messageRevisionChanged();
}

void QmlChatController::setBusy(bool busy, const QString& status)
{
    if (m_busy != busy) {
        m_busy = busy;
        emit busyChanged();
    }
    const QString nextStatus = status.isEmpty()
        ? (busy ? QStringLiteral("处理中") : QStringLiteral("就绪"))
        : status;
    if (m_statusMessage != nextStatus) {
        m_statusMessage = nextStatus;
        emit statusMessageChanged();
    }
}

void QmlChatController::finishRequest(const QString& status)
{
    m_streamUpdateTimer->stop();
    m_streamUpdatePending = false;
    m_activeAssistantIndex = -1;
    if (Conversation* conversation = currentConversation()) {
        conversation->touch();
        conversation->updateTitleFromFirstMessage();
    }
    setBusy(false, status.isEmpty() ? QStringLiteral("就绪") : status);
    saveConversations();
    refreshConversations();
    refreshMessages(true);
    emit currentChanged();
}

bool QmlChatController::ensureRequestConfig()
{
    const QUrl endpoint = normalizedChatEndpoint(m_config.endpoint);
    if (!endpoint.isValid() || endpoint.host().isEmpty()
        || (endpoint.scheme() != QStringLiteral("http")
            && endpoint.scheme() != QStringLiteral("https"))) {
        m_errorMessage = QStringLiteral("接口地址未配置，请先完成模型设置。");
        emit errorMessageChanged();
        emit settingsRequested(m_errorMessage);
        return false;
    }
    m_config.endpoint = endpoint;
    if (m_config.provider == QStringLiteral("deepseek")
        && effectiveApiKey(m_config).isEmpty()) {
        m_errorMessage = QStringLiteral(
            "DeepSeek 请求需要 API Key，可在设置中填写或使用环境变量。");
        emit errorMessageChanged();
        emit settingsRequested(m_errorMessage);
        return false;
    }
    return true;
}

void QmlChatController::appendLocalError(const QString& message)
{
    ChatMessage* assistant = activeAssistantMessage();
    if (!assistant) {
        return;
    }
    assistant->error = true;
    if (assistant->content.trimmed().isEmpty()) {
        assistant->content = message;
    } else {
        assistant->content += QStringLiteral(
            "\n\n> **请求中断**\n>\n> %1").arg(message);
    }
    m_messageModel->updateMessage(
        m_activeAssistantIndex, *assistant, false);
    ++m_messageRevision;
    emit messageRevisionChanged();
}

void QmlChatController::onContentDelta(const QString& text)
{
    ChatMessage* assistant = activeAssistantMessage();
    if (!assistant) {
        return;
    }
    assistant->content += text;
    scheduleStreamingMessageUpdate();
    setBusy(true, assistant->reasoning.isEmpty()
        ? QStringLiteral("正在回答") : QStringLiteral("正在组织回答"));
}

void QmlChatController::onReasoningDelta(const QString& text)
{
    ChatMessage* assistant = activeAssistantMessage();
    if (!assistant) {
        return;
    }
    assistant->reasoning += text;
    scheduleStreamingMessageUpdate();
    setBusy(true, QStringLiteral("正在深度思考"));
}

void QmlChatController::scheduleStreamingMessageUpdate()
{
    m_streamUpdatePending = true;
    if (!m_streamUpdateTimer->isActive()) {
        m_streamUpdateTimer->start();
    }
}

void QmlChatController::flushStreamingMessageUpdate()
{
    if (!m_streamUpdatePending || m_activeAssistantIndex < 0) {
        m_streamUpdatePending = false;
        return;
    }
    m_streamUpdatePending = false;
    const ChatMessage* assistant = activeAssistantMessage();
    if (!assistant) {
        return;
    }
    m_messageModel->updateMessage(
        m_activeAssistantIndex, *assistant, true);
    ++m_messageRevision;
    emit messageRevisionChanged();
}

void QmlChatController::onRequestCompleted(const QString& finishReason)
{
    ChatMessage* assistant = activeAssistantMessage();
    if (!assistant) {
        finishRequest(QStringLiteral("响应丢失"));
        return;
    }
    assistant->finishReason = finishReason;
    if (assistant->content.trimmed().isEmpty()) {
        assistant->error = true;
        assistant->content = assistant->reasoning.isEmpty()
            ? QStringLiteral("模型没有返回可显示的回答。")
            : QStringLiteral("模型只返回了思考过程，没有返回最终回答。");
        m_messageModel->updateMessage(
            m_activeAssistantIndex, *assistant, false);
        finishRequest(QStringLiteral("回答为空"));
        return;
    }
    finishRequest(QStringLiteral("完成"));
}

void QmlChatController::onRequestFailed(const QString& message)
{
    appendLocalError(message);
    m_errorMessage = message;
    emit errorMessageChanged();
    finishRequest(QStringLiteral("请求失败"));
}

void QmlChatController::onRequestCanceled()
{
    ChatMessage* assistant = activeAssistantMessage();
    if (assistant) {
        assistant->finishReason = QStringLiteral("canceled");
        if (assistant->content.trimmed().isEmpty()) {
            assistant->content = QStringLiteral("已停止生成。");
        }
        m_messageModel->updateMessage(
            m_activeAssistantIndex, *assistant, false);
    }
    finishRequest(QStringLiteral("已停止"));
}


