#include "ai/ConversationController.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

namespace {
QByteArray httpResponse(const QByteArray& body)
{
    QByteArray response =
        QByteArrayLiteral(
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: application/json\r\n");
    response +=
        "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    response += QByteArrayLiteral("Connection: close\r\n\r\n");
    response += body;
    return response;
}

QByteArray toolCallBody(int requestIndex)
{
    QJsonObject function;
    function.insert(
        QStringLiteral("name"), QStringLiteral("diagnostic"));
    function.insert(
        QStringLiteral("arguments"), QStringLiteral("{}"));
    QJsonObject call;
    call.insert(
        QStringLiteral("id"),
        QStringLiteral("call_%1").arg(requestIndex));
    call.insert(QStringLiteral("type"), QStringLiteral("function"));
    call.insert(QStringLiteral("function"), function);
    QJsonObject message;
    message.insert(
        QStringLiteral("role"), QStringLiteral("assistant"));
    message.insert(QStringLiteral("content"), QString());
    message.insert(
        QStringLiteral("tool_calls"), QJsonArray{call});
    QJsonObject choice;
    choice.insert(QStringLiteral("message"), message);
    choice.insert(
        QStringLiteral("finish_reason"),
        QStringLiteral("tool_calls"));
    QJsonObject root;
    root.insert(
        QStringLiteral("choices"), QJsonArray{choice});
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

QByteArray completedBody(const QString& text)
{
    QJsonObject message;
    message.insert(
        QStringLiteral("role"), QStringLiteral("assistant"));
    message.insert(QStringLiteral("content"), text);
    QJsonObject choice;
    choice.insert(QStringLiteral("message"), message);
    choice.insert(
        QStringLiteral("finish_reason"), QStringLiteral("stop"));
    QJsonObject root;
    root.insert(
        QStringLiteral("choices"), QJsonArray{choice});
    return QJsonDocument(root).toJson(QJsonDocument::Compact);
}
} // namespace

class ConversationContinuationTest final : public QObject
{
    Q_OBJECT

private slots:
    void continuesPendingToolCallsAfterLimit();
};

void ConversationContinuationTest::continuesPendingToolCallsAfterLimit()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    int requests = 0;
    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, &requests]() {
            while (QTcpSocket* socket = server.nextPendingConnection()) {
                QObject::connect(
                    socket, &QTcpSocket::readyRead, socket,
                    [socket, &requests]() {
                        if (socket->property("responded").toBool()
                            || !socket->readAll().contains("\r\n\r\n")) {
                            return;
                        }
                        socket->setProperty("responded", true);
                        ++requests;
                        const QByteArray body =
                            requests <= 13
                            ? toolCallBody(requests)
                            : completedBody(QStringLiteral("finished"));
                        socket->write(httpResponse(body));
                        socket->flush();
                    });
            }
        });

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ConversationController controller(
        QString(), directory.filePath(QStringLiteral("conversations.json")));
    AppConfig config;
    config.provider = QStringLiteral("ollama");
    config.endpoint = QUrl(
        QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
            .arg(server.serverPort()));
    config.model = QStringLiteral("test-model");
    config.stream = false;
    config.maxTokens = 1024;
    controller.setConfig(config);
    QVERIFY(controller.load());

    QSignalSpy limitSpy(
        &controller, &ConversationController::toolRoundLimitReached);
    QSignalSpy finishedSpy(
        &controller, &ConversationController::requestFinished);
    connect(
        &controller, &ConversationController::toolCallsRequested,
        &controller,
        [&controller](const ChatToolCalls& calls) {
            QTimer::singleShot(0, &controller, [&controller, calls] {
                QVector<ChatToolResult> results;
                for (const ChatToolCall& call : calls) {
                    ChatToolResult result;
                    result.toolCallId = call.id;
                    result.content = QStringLiteral("{\"ok\":true}");
                    results.append(result);
                }
                controller.submitToolResults(results);
            });
        });

    QVERIFY(controller.send(QStringLiteral("begin")));
    QTRY_COMPARE_WITH_TIMEOUT(limitSpy.count(), 1, 5000);
    QVERIFY(controller.isToolLimitPaused());
    QCOMPARE(requests, 13);

    QVERIFY(controller.continueAfterToolLimit());
    QTRY_VERIFY_WITH_TIMEOUT(!controller.isBusy(), 5000);
    QVERIFY(!controller.isToolLimitPaused());
    QCOMPARE(requests, 14);
    QVERIFY(finishedSpy.count() >= 2);
}

QTEST_MAIN(ConversationContinuationTest)

#include "tst_conversation_continuation.moc"
