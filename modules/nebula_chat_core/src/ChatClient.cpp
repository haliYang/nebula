#include "nebula/chat/ChatClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

#include <algorithm>

namespace {
constexpr int kNetworkTimeoutMs = 180000;

QJsonObject toolCallJson(const ChatToolCall& call)
{
    QJsonObject function;
    function.insert(QStringLiteral("name"), call.name);
    function.insert(QStringLiteral("arguments"), call.arguments);
    QJsonObject object;
    object.insert(QStringLiteral("id"), call.id);
    object.insert(QStringLiteral("type"), QStringLiteral("function"));
    object.insert(QStringLiteral("function"), function);
    return object;
}

ChatToolCall parseToolCall(const QJsonObject& object)
{
    ChatToolCall call;
    call.id = object.value(QStringLiteral("id")).toString();
    const QJsonObject function =
        object.value(QStringLiteral("function")).toObject();
    call.name = function.value(QStringLiteral("name")).toString();
    const QJsonValue arguments =
        function.value(QStringLiteral("arguments"));
    if (arguments.isString()) {
        call.arguments = arguments.toString();
    } else if (arguments.isObject() || arguments.isArray()) {
        call.arguments = QString::fromUtf8(
            QJsonDocument(arguments.isObject()
                              ? QJsonDocument(arguments.toObject())
                              : QJsonDocument(arguments.toArray()))
                .toJson(QJsonDocument::Compact));
    }
    return call;
}

QString contentText(const QJsonValue& value)
{
    if (value.isString()) {
        return value.toString();
    }
    if (value.isObject()) {
        const QJsonObject object = value.toObject();
        QString text = object.value(QStringLiteral("text")).toString();
        if (text.isEmpty()) {
            text = object.value(QStringLiteral("content")).toString();
        }
        return text;
    }
    if (!value.isArray()) {
        return QString();
    }
    QString result;
    for (const QJsonValue& part : value.toArray()) {
        result += contentText(part);
    }
    return result;
}
}

ChatClient::ChatClient(QObject* parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{
}

bool ChatClient::send(const ChatRequest& request)
{
    if (m_busy || !m_reply.isNull() || m_retryPending) {
        emit failed(QStringLiteral("已有一个请求正在进行"));
        return false;
    }
    m_lastRequest = request;
    m_retryCount = 0;
    return startRequest(request, false);
}

bool ChatClient::startRequest(
    const ChatRequest& request,
    bool retrying)
{
    // 一个 ChatClient 只承载一个正在进行的请求，界面层通过 isBusy() 控制按钮状态。
    if ((!retrying && (m_busy || m_retryPending))
        || !m_reply.isNull()) {
        emit failed(QStringLiteral("已有一个请求正在进行"));
        return false;
    }

    const QUrl endpoint = request.endpoint;
    if (!endpoint.isValid()
        || (endpoint.scheme() != QStringLiteral("http")
            && endpoint.scheme() != QStringLiteral("https"))) {
        emit failed(QStringLiteral("API 地址无效，仅支持 HTTP 或 HTTPS"));
        return false;
    }
    if (request.model.trimmed().isEmpty()) {
        emit failed(QStringLiteral("请选择或填写模型名称"));
        return false;
    }

    // system 提示只由当前配置产生；历史中的错误消息不能回传给模型。
    QJsonArray messages;
    if (!request.systemPrompt.trimmed().isEmpty()) {
        QJsonObject systemMessage;
        systemMessage.insert(QStringLiteral("role"), QStringLiteral("system"));
        systemMessage.insert(QStringLiteral("content"), request.systemPrompt.trimmed());
        messages.append(systemMessage);
    }
    for (const ChatMessage& message : request.messages) {
        if (message.role == ChatRole::System || message.error) {
            continue;
        }
        if (message.content.isEmpty() && message.toolCalls.isEmpty()
            && message.role != ChatRole::Tool) {
            continue;
        }
        QJsonObject object;
        object.insert(QStringLiteral("role"), ChatMessage::roleName(message.role));
        object.insert(QStringLiteral("content"), message.content);
        if (!message.toolCalls.isEmpty()) {
            QJsonArray calls;
            for (const ChatToolCall& call : message.toolCalls) {
                calls.append(toolCallJson(call));
            }
            object.insert(QStringLiteral("tool_calls"), calls);
        }
        if (message.role == ChatRole::Tool
            && !message.toolCallId.isEmpty()) {
            object.insert(
                QStringLiteral("tool_call_id"), message.toolCallId);
        }
        messages.append(object);
    }
    if (messages.isEmpty()) {
        emit failed(QStringLiteral("没有可发送的消息"));
        return false;
    }

    QJsonObject body;
    body.insert(QStringLiteral("model"), request.model.trimmed());
    body.insert(QStringLiteral("messages"), messages);
    body.insert(QStringLiteral("stream"), request.stream);
    body.insert(QStringLiteral("temperature"), request.temperature);
    if (request.maxTokens > 0) {
        body.insert(QStringLiteral("max_tokens"), request.maxTokens);
    }
    if (!request.tools.isEmpty()) {
        QJsonArray tools;
        for (const ChatToolSpec& tool : request.tools) {
            QJsonObject function;
            function.insert(QStringLiteral("name"), tool.name);
            function.insert(
                QStringLiteral("description"), tool.description);
            function.insert(
                QStringLiteral("parameters"), tool.parameters);
            QJsonObject object;
            object.insert(
                QStringLiteral("type"), QStringLiteral("function"));
            object.insert(QStringLiteral("function"), function);
            tools.append(object);
        }
        body.insert(QStringLiteral("tools"), tools);
        body.insert(
            QStringLiteral("tool_choice"), QStringLiteral("auto"));
    }

    QNetworkRequest networkRequest(endpoint);
#if QT_VERSION >= QT_VERSION_CHECK(5, 9, 0)
    // Qt 5 的 HTTP/2 连接池在连续多轮工具调用后，部分服务会返回
    // HTTP 0、0 字节且 QNetworkReply 仍报告 NoError。Chat Completions
    // 请求量很小，固定使用 HTTP/1.1 可避开这类连接复用问题。
    networkRequest.setAttribute(
        QNetworkRequest::Http2AllowedAttribute, false);
#endif
    networkRequest.setHeader(
        QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    networkRequest.setRawHeader("Accept",
        request.stream ? QByteArrayLiteral("text/event-stream")
                       : QByteArrayLiteral("application/json"));
    networkRequest.setRawHeader("User-Agent", QByteArrayLiteral("NebulaChat/1.0"));
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    networkRequest.setTransferTimeout(kNetworkTimeoutMs);
#endif
    if (!request.apiKey.trimmed().isEmpty()) {
        networkRequest.setRawHeader(
            "Authorization",
            QByteArrayLiteral("Bearer ") + request.apiKey.trimmed().toUtf8());
    }

    // 必须先清空旧 SSE 状态，再绑定新 reply，防止迟到数据混入本次请求。
    resetState();
    m_streaming = request.stream;
    m_busy = true;
    m_reply = m_network->post(
        networkRequest, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::readyRead, this, &ChatClient::onReadyRead);
    connect(m_reply, &QNetworkReply::finished, this, &ChatClient::onFinished);
    if (!retrying) {
        emit started();
    }
    return true;
}

bool ChatClient::scheduleRetry()
{
    if (m_retryPending || m_retryCount > 0) {
        return false;
    }
    m_retryPending = true;
    ++m_retryCount;
    releaseReply();
    resetState();
    // 兼容服务在多轮工具调用后可能复用已失效的 HTTP/2 连接。
    // 清空连接缓存，让重试建立一条新连接。
    m_network->clearConnectionCache();
    const ChatRequest request = m_lastRequest;
    QTimer::singleShot(350, this, [this, request] {
        if (!m_retryPending) {
            return;
        }
        m_retryPending = false;
        startRequest(request, true);
    });
    return true;
}

void ChatClient::cancel()
{
    if (m_retryPending) {
        m_retryPending = false;
        m_busy = false;
        emit canceled();
        resetState();
        return;
    }
    if (!m_busy || m_reply.isNull()) {
        return;
    }
    m_canceling = true;
    m_reply->abort();
}

bool ChatClient::isBusy() const
{
    return m_busy;
}

void ChatClient::onReadyRead()
{
    if (m_reply.isNull()) {
        return;
    }
    const QByteArray data = m_reply->readAll();
    if (data.isEmpty()) {
        return;
    }
    m_rawResponse.append(data);
    if (m_streaming) {
        processSseEvents(m_parser.feed(data));
    }
}

void ChatClient::onFinished()
{
    if (m_reply.isNull()) {
        return;
    }

    const QByteArray remaining = m_reply->readAll();
    if (!remaining.isEmpty()) {
        m_rawResponse.append(remaining);
        if (m_streaming) {
            processSseEvents(m_parser.feed(remaining));
        }
    }
    if (!m_busy || m_reply.isNull()) {
        return;
    }

    // abort() 同样会进入 finished，主动取消必须先于普通网络错误判断。
    if (m_canceling
        || m_reply->error() == QNetworkReply::OperationCanceledError) {
        finishCanceled();
        return;
    }
    if (m_completed) {
        return;
    }

    const int statusCode = m_reply->attribute(
        QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError networkError = m_reply->error();
    const bool retryableTransportFailure =
        statusCode <= 0
        || m_rawResponse.trimmed().isEmpty()
        || networkError == QNetworkReply::RemoteHostClosedError
        || networkError == QNetworkReply::ConnectionRefusedError
        || networkError == QNetworkReply::TemporaryNetworkFailureError
        || networkError == QNetworkReply::TimeoutError;
    if ((retryableTransportFailure || statusCode >= 500)
        && scheduleRetry()) {
        return;
    }
    if (statusCode >= 400) {
        finishFailure(httpErrorMessage(
            statusCode, extractApiError(m_rawResponse, statusCode)));
        return;
    }
    if (networkError != QNetworkReply::NoError) {
        finishFailure(QStringLiteral("网络错误：%1").arg(m_reply->errorString()));
        return;
    }

    // 部分服务不发送尾部空行，连接结束时必须 flush 解析器。
    if (m_streaming) {
        const QList<QByteArray> finalEvents = m_parser.finish();
        processSseEvents(finalEvents);
        if (!m_busy || m_reply.isNull() || m_completed) {
            return;
        }
        const QByteArray trimmedResponse = m_rawResponse.trimmed();
        // 少数兼容服务忽略 stream=true，直接返回 application/json。
        // 只有完全没有 SSE data 行时才回退，避免覆盖正常流式事件。
        if (!trimmedResponse.isEmpty()
            && !trimmedResponse.contains("data:")
            && (trimmedResponse.startsWith('{')
                || trimmedResponse.startsWith('['))) {
            m_streaming = false;
            if (processNonStreamingResponse(m_rawResponse)) {
                return;
            }
        }
        if (trimmedResponse.isEmpty()) {
            finishFailure(
                statusCode > 0
                    ? QStringLiteral(
                          "服务返回了空响应（HTTP %1），已自动重试一次。")
                          .arg(statusCode)
                    : QStringLiteral(
                          "服务在返回 HTTP 响应前关闭了连接，"
                          "已自动重试一次。"));
            return;
        }
        QString reason = m_finishReason.trimmed();
        if (reason.isEmpty()) {
            reason = QStringLiteral("stop");
        }
        finishSuccess(reason);
        return;
    }

    if (!processNonStreamingResponse(m_rawResponse)) {
        const QByteArray trimmed = m_rawResponse.trimmed();
        QString message =
            QStringLiteral("服务响应无法解析（HTTP %1）")
                .arg(statusCode);
        if (trimmed.isEmpty()) {
            message += QStringLiteral("，响应正文为空");
        } else {
            message += QStringLiteral("，返回 %1 字节")
                           .arg(trimmed.size());
        }
        finishFailure(message);
    }
}

void ChatClient::processSseEvents(const QList<QByteArray>& events)
{
    for (const QByteArray& event : events) {
        if (!processSseEvent(event)) {
            return;
        }
    }
}

bool ChatClient::processSseEvent(const QByteArray& event)
{
    const QByteArray data = event.trimmed();
    if (data.isEmpty()) {
        return true;
    }
    // [DONE] 是逻辑结束点，不必等待服务器主动关闭 TCP 连接。
    if (data == QByteArrayLiteral("[DONE]")) {
        QString reason = m_finishReason.trimmed();
        finishSuccess(reason.isEmpty() ? QStringLiteral("stop") : reason);
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        finishFailure(QStringLiteral("流式响应格式错误：%1")
                          .arg(parseError.errorString()));
        return false;
    }

    const QJsonObject root = document.object();
    if (root.contains(QStringLiteral("error"))) {
        const QJsonObject error = root.value(QStringLiteral("error")).toObject();
        const QString message = error.value(QStringLiteral("message")).toString();
        finishFailure(QStringLiteral("API 错误：%1")
                          .arg(message.isEmpty() ? QStringLiteral("未知错误") : message));
        return false;
    }

    // 标准流式结构为 choices[0].delta，可同时携带思考过程和正文。
    const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty() || !choices.first().isObject()) {
        return true;
    }
    const QJsonObject choice = choices.first().toObject();
    const QString finishReason = choice.value(QStringLiteral("finish_reason")).toString();
    if (!finishReason.isEmpty()) {
        m_finishReason = finishReason;
    }

    const QJsonObject delta = choice.value(QStringLiteral("delta")).toObject();
    QString reasoning = delta.value(QStringLiteral("reasoning_content")).toString();
    if (reasoning.isEmpty()) {
        reasoning = delta.value(QStringLiteral("reasoning")).toString();
    }
    if (!reasoning.isEmpty()) {
        emit reasoningDelta(reasoning);
    }
    const QString content =
        contentText(delta.value(QStringLiteral("content")));
    if (!content.isEmpty()) {
        emit contentDelta(content);
    }
    const QJsonArray toolCalls =
        delta.value(QStringLiteral("tool_calls")).toArray();
    for (int position = 0; position < toolCalls.size(); ++position) {
        const QJsonObject value = toolCalls.at(position).toObject();
        const int index = value.contains(QStringLiteral("index"))
            ? value.value(QStringLiteral("index")).toInt(position)
            : position;
        ChatToolCall& call = m_streamingToolCalls[index];
        const QString id = value.value(QStringLiteral("id")).toString();
        if (!id.isEmpty()) {
            call.id = id;
        }
        const QJsonObject function =
            value.value(QStringLiteral("function")).toObject();
        const QString name =
            function.value(QStringLiteral("name")).toString();
        if (!name.isEmpty()) {
            call.name += name;
        }
        const QJsonValue arguments =
            function.value(QStringLiteral("arguments"));
        if (arguments.isString()) {
            call.arguments += arguments.toString();
        } else if (arguments.isObject() || arguments.isArray()) {
            call.arguments += QString::fromUtf8(
                QJsonDocument(arguments.isObject()
                                  ? QJsonDocument(arguments.toObject())
                                  : QJsonDocument(arguments.toArray()))
                    .toJson(QJsonDocument::Compact));
        }
    }
    return true;
}

bool ChatClient::processNonStreamingResponse(const QByteArray& body)
{
    if (body.trimmed().isEmpty()) {
        const int statusCode =
            m_reply
                ? m_reply
                      ->attribute(
                          QNetworkRequest::HttpStatusCodeAttribute)
                      .toInt()
                : 0;
        finishFailure(
            statusCode > 0
                ? QStringLiteral(
                      "服务返回了空响应（HTTP %1），已自动重试一次。")
                      .arg(statusCode)
                : QStringLiteral(
                      "服务在返回 HTTP 响应前关闭了连接，"
                      "已自动重试一次。"));
        return true;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        // 某些兼容服务忽略 stream=false 仍返回 SSE。仅当正文确实包含
        // data 行时切换解析路径，避免把损坏的普通 JSON 当成成功响应。
        if (body.contains("data:")) {
            SseParser fallback;
            m_streaming = true;
            processSseEvents(fallback.feed(body));
            if (m_busy) {
                processSseEvents(fallback.finish());
            }
            m_streaming = false;
            if (!m_busy || m_completed) {
                return true;
            }
        }
        if (scheduleRetry()) {
            return true;
        }
        finishFailure(
            QStringLiteral(
                "服务响应不是有效 JSON（HTTP %1，%2 字节）：%3")
                .arg(m_reply
                         ? m_reply->attribute(
                               QNetworkRequest::HttpStatusCodeAttribute)
                               .toInt()
                         : 0)
                .arg(body.trimmed().size())
                .arg(parseError.errorString()));
        return true;
    }

    const QJsonObject root = document.object();
    if (root.contains(QStringLiteral("error"))) {
        const QJsonValue errorValue = root.value(QStringLiteral("error"));
        const QJsonObject error = errorValue.toObject();
        QString message =
            error.value(QStringLiteral("message")).toString().trimmed();
        if (message.isEmpty() && errorValue.isString()) {
            message = errorValue.toString().trimmed();
        }
        finishFailure(QStringLiteral("API 错误：%1")
                          .arg(message.isEmpty()
                                   ? QStringLiteral("未知错误")
                                   : message));
        return true;
    }

    // 非流式响应把完整正文放在 choices[0].message 中。
    const QJsonArray choices = root.value(QStringLiteral("choices")).toArray();
    if (choices.isEmpty() || !choices.first().isObject()) {
        finishFailure(QStringLiteral(
            "服务响应缺少 choices[0]（HTTP %1）")
                          .arg(
                              m_reply
                                  ? m_reply->attribute(
                                        QNetworkRequest::
                                            HttpStatusCodeAttribute)
                                        .toInt()
                                  : 0));
        return true;
    }
    const QJsonObject choice = choices.first().toObject();
    const QJsonObject message = choice.value(QStringLiteral("message")).toObject();
    QString reasoning = message.value(QStringLiteral("reasoning_content")).toString();
    if (reasoning.isEmpty()) {
        reasoning = message.value(QStringLiteral("reasoning")).toString();
    }
    if (!reasoning.isEmpty()) {
        emit reasoningDelta(reasoning);
    }
    QString content =
        contentText(message.value(QStringLiteral("content")));
    if (content.isEmpty()) {
        content = contentText(choice.value(QStringLiteral("text")));
    }
    if (!content.isEmpty()) {
        emit contentDelta(content);
    }
    const QJsonArray toolCalls =
        message.value(QStringLiteral("tool_calls")).toArray();
    for (int index = 0; index < toolCalls.size(); ++index) {
        const ChatToolCall call =
            parseToolCall(toolCalls.at(index).toObject());
        if (!call.id.isEmpty() && !call.name.isEmpty()) {
            m_streamingToolCalls.insert(index, call);
        }
    }
    finishSuccess(choice.value(QStringLiteral("finish_reason"))
                      .toString(QStringLiteral("stop")));
    return true;
}

QString ChatClient::extractApiError(const QByteArray& body, int statusCode) const
{
    const QJsonDocument document = QJsonDocument::fromJson(body);
    if (document.isObject()) {
        const QJsonObject root = document.object();
        if (root.contains(QStringLiteral("error"))) {
            const QJsonValue errorValue = root.value(QStringLiteral("error"));
            if (errorValue.isObject()) {
                const QString message = errorValue.toObject()
                    .value(QStringLiteral("message")).toString().trimmed();
                if (!message.isEmpty()) {
                    return message;
                }
            } else if (errorValue.isString()) {
                return errorValue.toString();
            }
        }
        const QString message = root.value(QStringLiteral("message")).toString().trimmed();
        if (!message.isEmpty()) {
            return message;
        }
    }

    const QString plainText = QString::fromUtf8(body).trimmed();
    if (!plainText.isEmpty()) {
        return plainText.left(500);
    }
    return QStringLiteral("HTTP %1").arg(statusCode);
}

QString ChatClient::httpErrorMessage(int statusCode, const QString& detail) const
{
    QString explanation;
    // HTTP 状态码只在此处解释一次，避免界面层散落协议判断。
    switch (statusCode) {
    case 400:
        explanation = QStringLiteral("请求参数错误");
        break;
    case 401:
        explanation = QStringLiteral("认证失败，请检查 API Key");
        break;
    case 403:
        explanation = QStringLiteral("没有访问该模型的权限");
        break;
    case 404:
        explanation = QStringLiteral("接口或模型不存在");
        break;
    case 402:
    case 422:
        explanation = QStringLiteral("请求无法处理，请检查账户余额和参数");
        break;
    case 429:
        explanation = QStringLiteral("请求过于频繁，请稍后重试");
        break;
    default:
        if (statusCode >= 500) {
            explanation = QStringLiteral("服务端暂时不可用，请稍后重试");
        } else {
            explanation = QStringLiteral("HTTP %1").arg(statusCode);
        }
        break;
    }
    return QStringLiteral("%1\n%2").arg(explanation, detail);
}

void ChatClient::finishSuccess(const QString& finishReason)
{
    if (!m_busy) {
        return;
    }
    m_completed = true;
    m_busy = false;
    releaseReply();
    if (!m_streamingToolCalls.isEmpty()) {
        QList<int> indexes = m_streamingToolCalls.keys();
        std::sort(indexes.begin(), indexes.end());
        ChatToolCalls calls;
        for (int index : indexes) {
            ChatToolCall call = m_streamingToolCalls.value(index);
            if (!call.id.isEmpty() && !call.name.isEmpty()) {
                calls.append(call);
            }
        }
        if (!calls.isEmpty()) {
            emit toolCallsReady(calls);
        }
    }
    emit completed(finishReason);
    resetState();
}

void ChatClient::finishFailure(const QString& message)
{
    if (!m_busy) {
        return;
    }
    m_busy = false;
    releaseReply();
    emit failed(message);
    resetState();
}

void ChatClient::finishCanceled()
{
    if (!m_busy) {
        return;
    }
    m_busy = false;
    releaseReply();
    emit canceled();
    resetState();
}

void ChatClient::releaseReply()
{
    if (m_reply.isNull()) {
        return;
    }
    // 先断开信号再 abort，防止 abort 的 finished 再次进入结束流程。
    m_reply->disconnect(this);
    m_reply->abort();
    m_reply->deleteLater();
    m_reply = nullptr;
}

void ChatClient::resetState()
{
    m_parser.reset();
    m_rawResponse.clear();
    m_finishReason.clear();
    m_streamingToolCalls.clear();
    m_streaming = false;
    m_canceling = false;
    m_completed = false;
}


