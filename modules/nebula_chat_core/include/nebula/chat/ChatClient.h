#pragma once

#include "nebula/chat/ChatTypes.h"
#include "nebula/chat/SseParser.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

/**
 * @brief 一次 Chat Completions 请求所需的完整参数。
 *
 * messages 应包含已经确定的历史消息；客户端会过滤本地错误消息，
 * 并把 systemPrompt 插入为请求中的第一条 system 消息。
 */
struct ChatRequest {
    QUrl endpoint;
    QString apiKey;
    QString model;
    QString systemPrompt;
    ChatMessages messages;
    QVector<ChatToolSpec> tools;
    bool stream = true;
    double temperature = 0.7;
    int maxTokens = 4096;
};

/**
 * @brief OpenAI Chat Completions 兼容客户端。
 *
 * 网络与协议逻辑全部封装在此类中：
 * - 负责 HTTP 请求和流式 SSE 解帧；
 * - 将 content/reasoning_content 转换为增量信号；
 * - 保证每次请求最终只发出 completed、failed、canceled 之一；
 * - 将用户取消与网络错误分开处理。
 */
class ChatClient : public QObject
{
    Q_OBJECT

public:
    explicit ChatClient(QObject* parent = nullptr);

    /// 启动请求；同一时刻只允许一个请求。
    bool send(const ChatRequest& request);
    /// 请求 abort，真正的 canceled 信号在 finished 后统一发出。
    void cancel();
    bool isBusy() const;

signals:
    /// 请求已经交给 QNetworkAccessManager。
    void started();
    /// 回答正文增量。
    void contentDelta(const QString& text);
    /// DeepSeek reasoning_content 等思考过程增量。
    void reasoningDelta(const QString& text);
    /// 模型请求调用工具；在 completed 之前发出。
    void toolCallsReady(const ChatToolCalls& calls);
    /// 正常结束；参数为 stop、length 等服务端 finish_reason。
    void completed(const QString& finishReason);
    /// 本地校验、网络、HTTP 或 API 错误。
    void failed(const QString& message);
    /// 用户主动取消。
    void canceled();

private slots:
    void onReadyRead();
    void onFinished();

private:
    bool startRequest(const ChatRequest& request, bool retrying);
    bool scheduleRetry();
    /// 按顺序消费完整 SSE data 事件。
    void processSseEvents(const QList<QByteArray>& events);
    /// 返回 false 表示当前请求已经结束。
    bool processSseEvent(const QByteArray& event);
    bool processNonStreamingResponse(const QByteArray& body);
    /// 从 API JSON 或原始响应中提取可读错误。
    QString extractApiError(const QByteArray& body, int statusCode) const;
    /// 将常见 HTTP 状态映射为面向用户的提示。
    QString httpErrorMessage(int statusCode, const QString& detail) const;
    /// 三条互斥结束路径，统一释放 reply 并清空状态。
    void finishSuccess(const QString& finishReason);
    void finishFailure(const QString& message);
    void finishCanceled();
    void releaseReply();
    void resetState();

    QNetworkAccessManager* m_network;
    QPointer<QNetworkReply> m_reply;
    SseParser m_parser;
    QByteArray m_rawResponse;
    QString m_finishReason;
    QHash<int, ChatToolCall> m_streamingToolCalls;
    ChatRequest m_lastRequest;
    bool m_busy = false;
    bool m_streaming = false;
    bool m_canceling = false;
    bool m_completed = false;
    bool m_retryPending = false;
    int m_retryCount = 0;
};


