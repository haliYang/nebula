#include "nebula/chat/ChatClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

namespace {
// Minimal local HTTP server helpers make protocol tests deterministic and
// independent of external API credentials or internet availability.
QByteArray httpResponse(const QByteArray& body, int statusCode = 200,
                        const QByteArray& contentType = "text/event-stream")
{
    const QByteArray reason =
        statusCode == 200 ? QByteArrayLiteral("OK") : QByteArrayLiteral("Error");
    QByteArray response =
        "HTTP/1.1 " + QByteArray::number(statusCode) + ' ' + reason + "\r\n";
    response += "Content-Type: " + contentType + "\r\n";
    response += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    response += "Connection: close\r\n\r\n";
    response += body;
    return response;
}

ChatRequest localRequest(const QUrl& endpoint)
{
    ChatRequest request;
    request.endpoint = endpoint;
    request.model = QStringLiteral("test-model");
    request.stream = true;
    ChatMessage user;
    user.role = ChatRole::User;
    user.content = QStringLiteral("hello");
    request.messages.append(user);
    return request;
}
}

class ChatClientTest : public QObject
{
    Q_OBJECT

private slots:
    void streamsContentAndReasoning();
    void parsesNonStreamingResponse();
    void reportsHttpErrors();
    void skipsFailedMessagesInRequestHistory();
    void streamsToolCallsAndSerializesToolProtocol();
    void acceptsJsonWhenStreamingRequested();
    void acceptsSseWhenNonStreamingRequested();
    void parsesObjectToolArguments();
    void reportsDetailedMalformedResponse();
    void retriesEmptyTransportResponseOnce();
    void persistsToolMessages();
};

void ChatClientTest::streamsContentAndReasoning()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray payload = QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"plan \"},"
        "\"finish_reason\":null}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"hello \"},"
        "\"finish_reason\":null}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"world\"},"
        "\"finish_reason\":\"stop\"}]}\n\n"
        "data: [DONE]\n\n");
    const QByteArray response = httpResponse(payload);

    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, response]() {
                    if (!socket->property("responded").toBool()) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    QSignalSpy contentSpy(&client, &ChatClient::contentDelta);
    QSignalSpy reasoningSpy(&client, &ChatClient::reasoningDelta);
    QSignalSpy completedSpy(&client, &ChatClient::completed);
    QSignalSpy failedSpy(&client, &ChatClient::failed);

    ChatRequest request = localRequest(QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
        .arg(server.serverPort())));
    QVERIFY(client.send(request));
    QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 3000);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(reasoningSpy.count(), 1);
    QCOMPARE(reasoningSpy.first().first().toString(), QStringLiteral("plan "));
    QCOMPARE(contentSpy.count(), 2);
    QCOMPARE(contentSpy.at(0).first().toString(), QStringLiteral("hello "));
    QCOMPARE(contentSpy.at(1).first().toString(), QStringLiteral("world"));
    QCOMPARE(completedSpy.first().first().toString(), QStringLiteral("stop"));
}

void ChatClientTest::parsesNonStreamingResponse()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray body = QByteArrayLiteral(
        "{\"choices\":[{\"message\":{\"role\":\"assistant\","
        "\"content\":\"complete answer\"},\"finish_reason\":\"stop\"}]}");
    const QByteArray response = httpResponse(body, 200, "application/json");

    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, response]() {
                    if (!socket->property("responded").toBool()) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    QSignalSpy contentSpy(&client, &ChatClient::contentDelta);
    QSignalSpy completedSpy(&client, &ChatClient::completed);
    ChatRequest request = localRequest(QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
        .arg(server.serverPort())));
    request.stream = false;
    QVERIFY(client.send(request));

    QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 3000);
    QCOMPARE(contentSpy.count(), 1);
    QCOMPARE(contentSpy.first().first().toString(),
             QStringLiteral("complete answer"));
}

void ChatClientTest::reportsHttpErrors()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray response = httpResponse(
        QByteArrayLiteral("{\"error\":{\"message\":\"bad key\"}}"),
        401, "application/json");

    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, response]() {
                    if (!socket->property("responded").toBool()) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    QSignalSpy failedSpy(&client, &ChatClient::failed);
    QVERIFY(client.send(localRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
                 .arg(server.serverPort())))));
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 3000);
    const QString error = failedSpy.first().first().toString();
    QVERIFY(error.contains(QStringLiteral("API Key")));
    QVERIFY(error.contains(QStringLiteral("bad key")));
}

void ChatClientTest::skipsFailedMessagesInRequestHistory()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QByteArray capturedRequest;
    const QByteArray response = httpResponse(QByteArrayLiteral("data: [DONE]\n\n"));

    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, &capturedRequest, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, &capturedRequest, response]() {
                    capturedRequest += socket->readAll();
                    if (!socket->property("responded").toBool()
                        && capturedRequest.contains("\r\n\r\n")) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    QSignalSpy completedSpy(&client, &ChatClient::completed);
    ChatRequest request = localRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
                 .arg(server.serverPort())));
    ChatMessage failed;
    failed.role = ChatRole::Assistant;
    failed.content = QStringLiteral("transport detail");
    failed.error = true;
    request.messages.append(failed);
    ChatMessage followUp;
    followUp.role = ChatRole::User;
    followUp.content = QStringLiteral("second question");
    request.messages.append(followUp);

    QVERIFY(client.send(request));
    QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 3000);

    const int bodyStart = capturedRequest.indexOf("\r\n\r\n");
    QVERIFY(bodyStart >= 0);
    const QJsonDocument document = QJsonDocument::fromJson(
        capturedRequest.mid(bodyStart + 4));
    QVERIFY(document.isObject());
    const QJsonArray messages =
        document.object().value(QStringLiteral("messages")).toArray();
    QCOMPARE(messages.size(), 2);
    for (const QJsonValue& value : messages) {
        QVERIFY(value.toObject().value(QStringLiteral("content")).toString()
                != QStringLiteral("transport detail"));
    }
}

void ChatClientTest::streamsToolCallsAndSerializesToolProtocol()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QByteArray capturedRequest;
    const QByteArray payload = QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,"
        "\"id\":\"call_1\",\"type\":\"function\",\"function\":{"
        "\"name\":\"mcp_mock_echo\",\"arguments\":\"{\\\"message\\\":\"}}]},"
        "\"finish_reason\":null}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"tool_calls\":[{\"index\":0,"
        "\"function\":{\"arguments\":\"\\\"hello\\\"}\"}}]},"
        "\"finish_reason\":\"tool_calls\"}]}\n\n"
        "data: [DONE]\n\n");
    const QByteArray response = httpResponse(payload);
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, &capturedRequest, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, &capturedRequest, response]() {
                    capturedRequest += socket->readAll();
                    if (!socket->property("responded").toBool()
                        && capturedRequest.contains("\r\n\r\n")) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    ChatToolCalls receivedCalls;
    connect(
        &client, &ChatClient::toolCallsReady,
        this, [this, &receivedCalls](const ChatToolCalls& calls) {
            receivedCalls = calls;
        });
    QSignalSpy completedSpy(&client, &ChatClient::completed);

    ChatRequest request = localRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
                 .arg(server.serverPort())));
    ChatToolSpec tool;
    tool.name = QStringLiteral("mcp_mock_echo");
    tool.description = QStringLiteral("Echo");
    QJsonObject schema;
    schema.insert(QStringLiteral("type"), QStringLiteral("object"));
    tool.parameters = schema;
    request.tools.append(tool);

    ChatMessage assistant;
    assistant.role = ChatRole::Assistant;
    assistant.toolCalls.append(ChatToolCall{
        QStringLiteral("call_0"),
        QStringLiteral("mcp_mock_echo"),
        QStringLiteral("{}")});
    request.messages.append(assistant);
    ChatMessage toolResult;
    toolResult.role = ChatRole::Tool;
    toolResult.toolCallId = QStringLiteral("call_0");
    toolResult.content = QStringLiteral("{\"ok\":true}");
    request.messages.append(toolResult);

    QVERIFY(client.send(request));
    QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 3000);
    QCOMPARE(receivedCalls.size(), 1);
    QCOMPARE(receivedCalls.first().id, QStringLiteral("call_1"));
    QCOMPARE(
        receivedCalls.first().name, QStringLiteral("mcp_mock_echo"));
    QCOMPARE(
        receivedCalls.first().arguments,
        QStringLiteral("{\"message\":\"hello\"}"));

    const int bodyStart = capturedRequest.indexOf("\r\n\r\n");
    QVERIFY(bodyStart >= 0);
    const QJsonObject body = QJsonDocument::fromJson(
        capturedRequest.mid(bodyStart + 4)).object();
    QCOMPARE(body.value(QStringLiteral("tools")).toArray().size(), 1);
    const QJsonArray messages =
        body.value(QStringLiteral("messages")).toArray();
    QCOMPARE(messages.size(), 3);
    QVERIFY(messages.at(1).toObject().contains(
        QStringLiteral("tool_calls")));
    QCOMPARE(
        messages.at(2).toObject()
            .value(QStringLiteral("tool_call_id")).toString(),
        QStringLiteral("call_0"));
}

void ChatClientTest::acceptsJsonWhenStreamingRequested()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray body = QByteArrayLiteral(
        "{\"choices\":[{\"message\":{\"role\":\"assistant\","
        "\"content\":[{\"type\":\"text\",\"text\":\"fallback \"},"
        "{\"type\":\"text\",\"text\":\"json\"}]},"
        "\"finish_reason\":\"stop\"}]}");
    const QByteArray response =
        httpResponse(body, 200, "application/json");
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, response]() {
                    if (!socket->property("responded").toBool()) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    QSignalSpy contentSpy(&client, &ChatClient::contentDelta);
    QSignalSpy completedSpy(&client, &ChatClient::completed);
    ChatRequest request = localRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
                 .arg(server.serverPort())));
    QVERIFY(client.send(request));
    QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 3000);
    QCOMPARE(contentSpy.count(), 1);
    QCOMPARE(
        contentSpy.first().first().toString(),
        QStringLiteral("fallback json"));
}

void ChatClientTest::acceptsSseWhenNonStreamingRequested()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray body = QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{\"content\":\"event \"},"
        "\"finish_reason\":null}]}\n\n"
        "data: [DONE]\n\n");
    const QByteArray response =
        httpResponse(body, 200, "text/event-stream");
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, response]() {
                    if (!socket->property("responded").toBool()) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    QSignalSpy contentSpy(&client, &ChatClient::contentDelta);
    QSignalSpy completedSpy(&client, &ChatClient::completed);
    ChatRequest request = localRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
                 .arg(server.serverPort())));
    request.stream = false;
    QVERIFY(client.send(request));
    QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 3000);
    QCOMPARE(
        contentSpy.first().first().toString(),
        QStringLiteral("event "));
}

void ChatClientTest::parsesObjectToolArguments()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray body = QByteArrayLiteral(
        "{\"choices\":[{\"message\":{\"role\":\"assistant\","
        "\"content\":\"\",\"tool_calls\":[{\"id\":\"call_obj\","
        "\"type\":\"function\",\"function\":{\"name\":\"novel_read\","
        "\"arguments\":{\"path\":\"01_构思/原始构想.md\"}}}]},"
        "\"finish_reason\":\"tool_calls\"}]}");
    const QByteArray response =
        httpResponse(body, 200, "application/json");
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, response]() {
                    if (!socket->property("responded").toBool()) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    ChatToolCalls receivedCalls;
    connect(
        &client, &ChatClient::toolCallsReady,
        this, [&receivedCalls](const ChatToolCalls& calls) {
            receivedCalls = calls;
        });
    QSignalSpy completedSpy(&client, &ChatClient::completed);
    ChatRequest request = localRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
                 .arg(server.serverPort())));
    request.stream = false;
    QVERIFY(client.send(request));
    QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 3000);
    QCOMPARE(receivedCalls.size(), 1);
    QCOMPARE(
        receivedCalls.first().arguments,
        QStringLiteral("{\"path\":\"01_构思/原始构想.md\"}"));
}

void ChatClientTest::reportsDetailedMalformedResponse()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray response = httpResponse(
        QByteArrayLiteral("<html>temporary gateway page</html>"),
        200, "text/html");
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, response]() {
                    if (!socket->property("responded").toBool()) {
                        socket->setProperty("responded", true);
                        socket->write(response);
                        socket->flush();
                    }
                });
        });

    ChatClient client;
    QSignalSpy failedSpy(&client, &ChatClient::failed);
    ChatRequest request = localRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
                 .arg(server.serverPort())));
    request.stream = false;
    QVERIFY(client.send(request));
    QTRY_COMPARE_WITH_TIMEOUT(failedSpy.count(), 1, 3000);
    const QString error = failedSpy.first().first().toString();
    QVERIFY(error.contains(QStringLiteral("不是有效 JSON")));
    QVERIFY(error.contains(QStringLiteral("HTTP 200")));
    QVERIFY(!error.contains(QStringLiteral("服务返回了无法解析的响应")));
}

void ChatClientTest::retriesEmptyTransportResponseOnce()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    int connections = 0;
    const QByteArray response = httpResponse(QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{\"content\":\"retried\"},"
        "\"finish_reason\":\"stop\"}]}\n\n"
        "data: [DONE]\n\n"));
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, &connections, response]() {
            while (QTcpSocket* socket = server.nextPendingConnection()) {
                ++connections;
                const int connection = connections;
                QObject::connect(
                    socket, &QTcpSocket::readyRead, socket,
                    [socket, response, connection]() {
                        socket->readAll();
                        if (socket->property("responded").toBool()) {
                            return;
                        }
                        socket->setProperty("responded", true);
                        if (connection == 1) {
                            socket->disconnectFromHost();
                            return;
                        }
                        socket->write(response);
                        socket->flush();
                    });
            }
        });

    ChatClient client;
    QSignalSpy startedSpy(&client, &ChatClient::started);
    QSignalSpy contentSpy(&client, &ChatClient::contentDelta);
    QSignalSpy completedSpy(&client, &ChatClient::completed);
    QSignalSpy failedSpy(&client, &ChatClient::failed);
    ChatRequest request = localRequest(
        QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
                 .arg(server.serverPort())));
    QVERIFY(client.send(request));
    QTRY_COMPARE_WITH_TIMEOUT(completedSpy.count(), 1, 5000);
    QCOMPARE(failedSpy.count(), 0);
    QCOMPARE(startedSpy.count(), 1);
    QCOMPARE(connections, 2);
    QCOMPARE(
        contentSpy.first().first().toString(),
        QStringLiteral("retried"));
}

void ChatClientTest::persistsToolMessages()
{
    ChatMessage assistant;
    assistant.role = ChatRole::Assistant;
    assistant.toolCalls.append(ChatToolCall{
        QStringLiteral("call_1"),
        QStringLiteral("mcp_mock_echo"),
        QStringLiteral("{\"message\":\"hello\"}")});
    const ChatMessage restoredAssistant =
        ChatMessage::fromJson(assistant.toJson());
    QCOMPARE(restoredAssistant.role, ChatRole::Assistant);
    QCOMPARE(restoredAssistant.toolCalls.size(), 1);
    QCOMPARE(
        restoredAssistant.toolCalls.first().id,
        QStringLiteral("call_1"));

    ChatMessage result;
    result.role = ChatRole::Tool;
    result.toolCallId = QStringLiteral("call_1");
    result.content = QStringLiteral("{\"ok\":true}");
    const ChatMessage restoredResult =
        ChatMessage::fromJson(result.toJson());
    QCOMPARE(restoredResult.role, ChatRole::Tool);
    QCOMPARE(restoredResult.toolCallId, QStringLiteral("call_1"));
    QCOMPARE(restoredResult.content, QStringLiteral("{\"ok\":true}"));
}

QTEST_MAIN(ChatClientTest)

#include "tst_chatclient.moc"


