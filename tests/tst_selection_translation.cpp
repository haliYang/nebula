#include <nebula/translation/SelectionTranslator.h>

#include <QHostAddress>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

class SelectionTranslationTest final : public QObject
{
    Q_OBJECT

private slots:
    void translatesAndCachesSelection();
    void normalizesModelOutput();
    void rejectsMissingConfiguration();
};

void SelectionTranslationTest::translatesAndCachesSelection()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    int requests = 0;
    QObject::connect(
        &server, &QTcpServer::newConnection,
        &server, [this, &server, &requests] {
            QTcpSocket* socket =
                server.nextPendingConnection();
            QObject::connect(
                socket, &QTcpSocket::readyRead,
                socket, [this, socket, &requests] {
                    const QByteArray request = socket->readAll();
                    if (!request.contains(
                            QByteArrayLiteral(
                                "Hello **world**"))) {
                        return;
                    }
                    ++requests;
                    const QByteArray body = QByteArrayLiteral(
                        "{\"choices\":[{\"message\":{\"role\":"
                        "\"assistant\",\"content\":\"```\\n"
                        "你好 **世界**\\n```\"},"
                        "\"finish_reason\":\"stop\"}]}");
                    const QByteArray response =
                        QByteArrayLiteral(
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: application/json\r\n"
                            "Connection: close\r\n"
                            "Content-Length: ")
                        + QByteArray::number(body.size())
                        + QByteArrayLiteral("\r\n\r\n")
                        + body;
                    socket->write(response);
                    socket->disconnectFromHost();
                });
        });

    Nebula::Translation::SelectionTranslator translator;
    QSignalSpy ready(
        &translator,
        &Nebula::Translation::SelectionTranslator::
            translationReady);
    QSignalSpy failed(
        &translator,
        &Nebula::Translation::SelectionTranslator::
            translationFailed);
    Nebula::Translation::SelectionTranslationConfig config;
    config.endpoint = QUrl(QStringLiteral(
        "http://127.0.0.1:%1/v1/chat/completions")
        .arg(server.serverPort()));
    config.model = QStringLiteral("test-model");
    const QString source =
        QStringLiteral("Hello **world**");
    translator.translate(source, config);
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 5000);
    QCOMPARE(failed.count(), 0);
    QCOMPARE(
        ready.first().at(1).toString(),
        QStringLiteral("你好 **世界**"));
    QCOMPARE(requests, 1);

    translator.translate(source, config);
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 2, 1000);
    QCOMPARE(requests, 1);
}

void SelectionTranslationTest::normalizesModelOutput()
{
    QCOMPARE(
        Nebula::Translation::SelectionTranslator::
            normalizedResult(
                QStringLiteral("```text\n译文内容\n```")),
        QStringLiteral("译文内容"));
    QCOMPARE(
        Nebula::Translation::SelectionTranslator::
            normalizedResult(QStringLiteral("译文：你好")),
        QStringLiteral("你好"));
}

void SelectionTranslationTest::rejectsMissingConfiguration()
{
    Nebula::Translation::SelectionTranslator translator;
    QSignalSpy failed(
        &translator,
        &Nebula::Translation::SelectionTranslator::
            translationFailed);
    translator.translate(
        QStringLiteral("Hello"),
        Nebula::Translation::SelectionTranslationConfig{});
    QCOMPARE(failed.count(), 1);
}

QTEST_GUILESS_MAIN(SelectionTranslationTest)

#include "tst_selection_translation.moc"
