#include "nebula/chat/SseParser.h"

#include <QtTest>

// These tests exercise framing boundaries rather than a live API, so a
// regression points directly at the incremental SSE parser.
class SseParserTest : public QObject
{
    Q_OBJECT

private slots:
    void parsesSplitEvents_data();
    void parsesSplitEvents();
    void parsesCrLf();
    void joinsMultipleDataLines();
    void finishFlushesPendingEvent();
    void resetClearsState();
};

void SseParserTest::parsesSplitEvents_data()
{
    QTest::addColumn<QList<QByteArray>>("parts");
    QTest::addColumn<int>("eventCount");
    QTest::addColumn<QByteArray>("firstEvent");

    QTest::newRow("single-feed")
        << QList<QByteArray>{QByteArrayLiteral("data: {\"a\":1}\n\n")}
        << 1 << QByteArrayLiteral("{\"a\":1}");
    QTest::newRow("split-json")
        << QList<QByteArray>{QByteArrayLiteral("da"),
                             QByteArrayLiteral("ta: {\"a\":1}\n"),
                             QByteArrayLiteral("\n")}
        << 1 << QByteArrayLiteral("{\"a\":1}");
    QTest::newRow("two-events")
        << QList<QByteArray>{QByteArrayLiteral(
               "data: one\n\ndata: two\n\n")}
        << 2 << QByteArrayLiteral("one");
}

void SseParserTest::parsesSplitEvents()
{
    QFETCH(QList<QByteArray>, parts);
    QFETCH(int, eventCount);
    QFETCH(QByteArray, firstEvent);

    SseParser parser;
    QList<QByteArray> events;
    for (const QByteArray& part : parts) {
        events += parser.feed(part);
    }
    QCOMPARE(events.size(), eventCount);
    QCOMPARE(events.first(), firstEvent);
}

void SseParserTest::parsesCrLf()
{
    SseParser parser;
    const QList<QByteArray> events = parser.feed(
        QByteArrayLiteral(": keep-alive\r\ndata: hello\r\n\r\n"));
    QCOMPARE(events, QList<QByteArray>{QByteArrayLiteral("hello")});
}

void SseParserTest::joinsMultipleDataLines()
{
    SseParser parser;
    const QList<QByteArray> events = parser.feed(
        QByteArrayLiteral("data: line one\ndata: line two\n\n"));
    QCOMPARE(events, QList<QByteArray>{
                         QByteArrayLiteral("line one\nline two")});
}

void SseParserTest::finishFlushesPendingEvent()
{
    SseParser parser;
    QVERIFY(parser.feed(QByteArrayLiteral("data: final")).isEmpty());
    QCOMPARE(parser.finish(), QList<QByteArray>{QByteArrayLiteral("final")});
}

void SseParserTest::resetClearsState()
{
    SseParser parser;
    parser.feed(QByteArrayLiteral("data: stale\n"));
    parser.reset();
    QVERIFY(parser.finish().isEmpty());
}

QTEST_APPLESS_MAIN(SseParserTest)

#include "tst_sseparser.moc"


