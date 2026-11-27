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

QTEST_MAIN(ChatClientTest)

#include "tst_chatclient.moc"


