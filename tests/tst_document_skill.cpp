#include "ai/DocumentSkillController.h"

#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

class DocumentSkillTest final : public QObject
{
    Q_OBJECT

private slots:
    void sendsSelectedSkillAndDocument();
};

void DocumentSkillTest::sendsSelectedSkillAndDocument()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QByteArray capturedRequest;
    const QByteArray body = QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{\"content\":\"# Revised\\n\\n"
        "Improved text.\"},\"finish_reason\":\"stop\"}]}\n\n"
        "data: [DONE]\n\n");
    connect(
        &server, &QTcpServer::newConnection, &server,
        [&] {
            QTcpSocket* socket = server.nextPendingConnection();
            connect(
                socket, &QTcpSocket::readyRead, socket,
                [socket, &capturedRequest, body] {
                    capturedRequest += socket->readAll();
                    int headerEnd =
                        capturedRequest.indexOf("\r\n\r\n");
                    if (headerEnd < 0
                        || socket->property("responded").toBool()) {
                        return;
                    }
                    socket->setProperty("responded", true);
                    QByteArray response =
                        QByteArrayLiteral(
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: text/event-stream\r\n"
                            "Content-Length: ")
                        + QByteArray::number(body.size())
                        + QByteArrayLiteral(
                            "\r\nConnection: close\r\n\r\n")
                        + body;
                    socket->write(response);
                    socket->flush();
                });
        });

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    DocumentSkillController controller(directory.path());
    AppConfig config;
    config.provider = QStringLiteral("test");
    config.endpoint = QUrl(
        QStringLiteral(
            "http://127.0.0.1:%1/v1/chat/completions")
            .arg(server.serverPort()));
    config.model = QStringLiteral("test-model");
    config.stream = true;

    Nebula::Skills::Skill skill;
    skill.id = QStringLiteral("writer");
    skill.name = QStringLiteral("Writer");
    skill.instructions = QStringLiteral(
        "Preserve facts and improve clarity.");
    Nebula::Skills::EditorAction action;
    action.id = QStringLiteral("polish");
    action.label = QStringLiteral("Polish selection");
    action.output = QStringLiteral("replaceSelection");
    action.write = true;
    QString error;
    QSignalSpy finished(
        &controller, &DocumentSkillController::finished);
    QVERIFY2(
        controller.process(
            config, skill, action,
            QStringLiteral("guide.md"),
            QStringLiteral("# Original\n\nText."),
            &error),
        qPrintable(error));
    QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 3000);
    QCOMPARE(
        finished.first().first().toString(),
        QStringLiteral("# Revised\n\nImproved text."));

    const int bodyStart = capturedRequest.indexOf("\r\n\r\n");
    QVERIFY(bodyStart >= 0);
    const QJsonObject request = QJsonDocument::fromJson(
        capturedRequest.mid(bodyStart + 4)).object();
    const QJsonArray messages =
        request.value(QStringLiteral("messages")).toArray();
    QCOMPARE(messages.size(), 2);
    const QString prompt =
        messages.at(1).toObject()
            .value(QStringLiteral("content")).toString();
    QVERIFY(prompt.contains(QStringLiteral("guide.md")));
    QVERIFY(prompt.contains(QStringLiteral("# Original")));
    const QString system =
        messages.at(0).toObject()
            .value(QStringLiteral("content")).toString();
    QVERIFY(system.contains(QStringLiteral(
        "Preserve facts and improve clarity.")));
    QVERIFY(system.contains(QStringLiteral(
        "只返回可直接替换原范围")));
}

QTEST_MAIN(DocumentSkillTest)

#include "tst_document_skill.moc"
