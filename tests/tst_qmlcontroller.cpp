#include "QmlChatController.h"
#include "QmlChatFeedAdapter.h"
#include "QmlMarkdownBlocks.h"
#include "QmlMessageModel.h"
#include "nebula/theme/widget/DesignThemeManager.h"

#include <QApplication>
#include <QDir>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWidget>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QtTest>

class QmlControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void loadsSharedConversationData();
    void adapterUpdatesSharedFeedIncrementally();
    void completedAnswerScrollBarDragKeepsPosition();
    void largeStreamKeepsEventLoopResponsive();
    void rendersInlineEmphasisAndCodeLines();
    void rendersRichBlockSemantics();
    void rendersEditorLocalImageBlock();
    void preservesExplicitHeadingNumbers();
    void parsesNativeDiagramsAndCharts();
    void typesetsDisplayMathWithoutWebEngine();
    void exposesThemesAndBackgroundVariants();
    void cleanupTestCase();
};

void QmlControllerTest::initTestCase()
{
    QCoreApplication::setOrganizationName(QStringLiteral("NebulaTests"));
    QCoreApplication::setApplicationName(QStringLiteral("QmlControllerTest"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(
        QSettings::IniFormat, QSettings::UserScope,
        QDir::tempPath() + QStringLiteral("/nebula-qml-controller-tests"));
    QVERIFY(DesignThemeManager::instance()->initialize());
}

void QmlControllerTest::loadsSharedConversationData()
{
    const QString dataFile = QStringLiteral(TEST_SOURCE_DIR)
        + QStringLiteral("/tests/data/markdown-showcase.json");
    QmlChatController controller(dataFile);
    QCOMPARE(controller.currentConversationIndex(), 0);
    QVERIFY(controller.currentTitle().contains(QStringLiteral("Markdown")));

    auto* model = qobject_cast<QmlMessageModel*>(controller.messagesModel());
    QVERIFY(model);
    QVERIFY(model->rowCount() >= 2);
    QVERIFY(model->data(model->index(1, 0), QmlMessageModel::Html)
        .toString().contains(QStringLiteral("<table>")));
    const QVariantList blocks = model->data(
        model->index(1, 0), QmlMessageModel::Blocks).toList();
    QVERIFY(!blocks.isEmpty());
    bool sawCode = false;
    bool sawTable = false;
    for (const QVariant& value : blocks) {
        const QVariantMap block = value.toMap();
        const QString type = block.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("code")) {
            sawCode = true;
            QVERIFY(!block.value(QStringLiteral("code")).toString().isEmpty());
            QVERIFY(!block.value(QStringLiteral("html")).toString().isEmpty());
            QVERIFY(block.value(QStringLiteral("html")).toString().contains(
                QStringLiteral("<br>")));
        } else if (type == QStringLiteral("table")) {
            sawTable = true;
            QVERIFY(!block.value(QStringLiteral("headers")).toList().isEmpty());
            QVERIFY(!block.value(QStringLiteral("rows")).toList().isEmpty());
        }
    }
    QVERIFY(sawCode);
    QVERIFY(sawTable);
}

void QmlControllerTest::adapterUpdatesSharedFeedIncrementally()
{
    QmlChatFeedAdapter adapter;
    QSignalSpy revisionSpy(
        &adapter, &QmlChatFeedAdapter::messageRevisionChanged);

    ChatMessages messages;
    ChatMessage question;
    question.role = ChatRole::User;
    question.content = QStringLiteral("解释 **QML**");
    messages.append(question);

    ChatMessage answer;
    answer.role = ChatRole::Assistant;
    answer.content = QStringLiteral("第一段");
    messages.append(answer);

    adapter.setMessages(messages, 1);
    auto* model = qobject_cast<QmlMessageModel*>(adapter.messagesModel());
    QVERIFY(model);
    QCOMPARE(adapter.messageCount(), 2);
    QCOMPARE(revisionSpy.count(), 1);
    QCOMPARE(
        model->data(model->index(1, 0), QmlMessageModel::IsStreaming).toBool(),
        true);

    QSignalSpy dataSpy(model, &QAbstractItemModel::dataChanged);
    messages[1].content += QStringLiteral("\n\n第二段 **增量内容**");
    adapter.updateMessage(1, messages.at(1), true);
    QCOMPARE(revisionSpy.count(), 2);
    QCOMPARE(dataSpy.count(), 1);
    const QVector<int> contentRoles =
        dataSpy.at(0).at(2).value<QVector<int>>();
    QVERIFY(contentRoles.contains(QmlMessageModel::Blocks));
    QVERIFY(!contentRoles.contains(QmlMessageModel::ReasoningHtml));
    const QVariantList blocks = model->data(
        model->index(1, 0), QmlMessageModel::Blocks).toList();
    QVERIFY(!blocks.isEmpty());
    QVERIFY(model->data(
        model->index(1, 0), QmlMessageModel::PlainContent)
        .toString().contains(QStringLiteral("增量内容")));

    messages[1].reasoning = QStringLiteral("只更新思考过程");
    adapter.updateMessage(1, messages.at(1), true);
    QCOMPARE(dataSpy.count(), 2);
    const QVector<int> reasoningRoles =
        dataSpy.at(1).at(2).value<QVector<int>>();
    QVERIFY(reasoningRoles.contains(QmlMessageModel::ReasoningHtml));
    QVERIFY(reasoningRoles.contains(QmlMessageModel::ReasoningBlocks));
    QVERIFY(!reasoningRoles.contains(QmlMessageModel::Blocks));
    const QVariantList reasoningBlocks = model->data(
        model->index(1, 0), QmlMessageModel::ReasoningBlocks).toList();
    QVERIFY(!reasoningBlocks.isEmpty());
}

void QmlControllerTest::completedAnswerScrollBarDragKeepsPosition()
{
    QmlChatFeedAdapter adapter;
    ChatMessages messages;

    ChatMessage question;
    question.role = ChatRole::User;
    question.content = QStringLiteral("请解释一个较长的 Markdown 回答");
    messages.append(question);

    ChatMessage answer;
    answer.role = ChatRole::Assistant;
    for (int section = 0; section < 18; ++section) {
        answer.content += QStringLiteral(
            "## 第 %1 节\n\n"
            "这是一段已完成回答的正文，用于验证拖动滚动条时列表位置稳定。"
            "内容包含 **强调**、`inline code` 和多个段落。\n\n"
            "```cpp\n"
            "int section_%1 = %1;\n"
            "```\n\n")
            .arg(section);
    }
    messages.append(answer);
    adapter.setMessages(messages, -1);

    QQuickWidget view;
    view.setAttribute(Qt::WA_DontShowOnScreen, true);
    view.setResizeMode(QQuickWidget::SizeRootObjectToView);
    view.rootContext()->setContextProperty(QStringLiteral("chatFeed"), &adapter);
    view.setSource(QUrl(QStringLiteral("qrc:/qml/ChatFeed.qml")));
    QCOMPARE(view.status(), QQuickWidget::Ready);
    view.resize(900, 600);
    view.show();
    QTest::qWait(500);

    QQuickItem* list = view.rootObject()->findChild<QQuickItem*>(
        QStringLiteral("messageList"));
    QQuickItem* scrollBar = view.rootObject()->findChild<QQuickItem*>(
        QStringLiteral("messageScrollBar"));
    QVERIFY(list);
    QVERIFY(scrollBar);
    QVERIFY(list->property("contentHeight").toReal()
            > list->height() + 300);
    QVERIFY(scrollBar->width() > 0);

    const qreal initialContentY = list->property("contentY").toReal();
    const qreal barPosition = scrollBar->property("thumbY").toReal();
    const qreal barSize = scrollBar->property("thumbHeight").toReal();
    const QPoint start = scrollBar->mapToScene(QPointF(
        scrollBar->width() / 2,
        barPosition + barSize / 2)).toPoint();
    const QPoint end = scrollBar->mapToScene(QPointF(
        scrollBar->width() / 2,
        scrollBar->height() * 0.78)).toPoint();

    QTest::mousePress(&view, Qt::LeftButton, Qt::NoModifier, start);
    QTest::qWait(30);
    QVERIFY2(scrollBar->property("dragging").toBool(),
        qPrintable(QStringLiteral(
            "mouse press missed scrollbar: geometry=%1,%2 %3x%4 press=%5,%6")
            .arg(scrollBar->x()).arg(scrollBar->y())
            .arg(scrollBar->width()).arg(scrollBar->height())
            .arg(start.x()).arg(start.y())));
    qreal previousPosition = initialContentY;
    for (int step = 1; step <= 12; ++step) {
        const QPoint point(
            start.x(), start.y() + (end.y() - start.y()) * step / 12);
        QMouseEvent moveEvent(
            QEvent::MouseMove, QPointF(point), Qt::NoButton,
            Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &moveEvent);
        QTest::qWait(20);
        const qreal currentPosition = list->property("contentY").toReal();
        QVERIFY2(currentPosition >= previousPosition - 1,
            qPrintable(QStringLiteral(
                "downward drag moved backwards at step %1: %2 -> %3")
                .arg(step).arg(previousPosition).arg(currentPosition)));
        previousPosition = currentPosition;
    }
    QTest::mouseRelease(&view, Qt::LeftButton, Qt::NoModifier, end);
    QTest::qWait(250);

    const qreal draggedContentY = list->property("contentY").toReal();
    QVERIFY2(draggedContentY > initialContentY + 100,
        qPrintable(QStringLiteral(
            "scrollbar drag did not move list: before=%1 after=%2")
            .arg(initialContentY).arg(draggedContentY)));

    // 回答已经结束，松开滚动条后位置必须保持不变，不能回弹或被自动跟随覆盖。
    QTest::qWait(1600);
    QCOMPARE(list->property("contentY").toReal(), draggedContentY);

    // 用户完成回答后通常位于列表底部。再从底部向中部拖动，验证滑块
    // 向上拖动时也不会被内容高度重算或自动跟随拉回末尾。
    const qreal contentHeight = list->property("contentHeight").toReal();
    const qreal listHeight = list->height();
    const qreal bottomContentY = qMax<qreal>(0, contentHeight - listHeight);
    list->setProperty("contentY", bottomContentY);
    QTest::qWait(120);
    const qreal bottomBarPosition =
        scrollBar->property("thumbY").toReal();
    const qreal bottomBarSize =
        scrollBar->property("thumbHeight").toReal();
    const QPoint bottomStart = scrollBar->mapToScene(QPointF(
        scrollBar->width() / 2,
        bottomBarPosition + bottomBarSize / 2)).toPoint();
    const QPoint upperEnd = scrollBar->mapToScene(QPointF(
        scrollBar->width() / 2,
        scrollBar->height() * 0.22)).toPoint();

    QTest::mousePress(&view, Qt::LeftButton,
                      Qt::NoModifier, bottomStart);
    previousPosition = list->property("contentY").toReal();
    for (int step = 1; step <= 12; ++step) {
        const QPoint point(
            bottomStart.x(),
            bottomStart.y() + (upperEnd.y() - bottomStart.y()) * step / 12);
        QMouseEvent moveEvent(
            QEvent::MouseMove, QPointF(point), Qt::NoButton,
            Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(&view, &moveEvent);
        QTest::qWait(20);
        const qreal currentPosition = list->property("contentY").toReal();
        QVERIFY2(currentPosition <= previousPosition + 1,
            qPrintable(QStringLiteral(
                "upward drag moved forwards at step %1: %2 -> %3")
                .arg(step).arg(previousPosition).arg(currentPosition)));
        previousPosition = currentPosition;
    }
    QTest::mouseRelease(&view, Qt::LeftButton,
                        Qt::NoModifier, upperEnd);
    QTest::qWait(250);
    const qreal upwardContentY = list->property("contentY").toReal();
    QVERIFY2(upwardContentY < bottomContentY - 100,
        qPrintable(QStringLiteral(
            "upward drag failed: bottom=%1 after=%2 bar=%3 size=%4 startY=%5 endY=%6")
            .arg(bottomContentY).arg(upwardContentY)
            .arg(bottomBarPosition).arg(bottomBarSize)
            .arg(bottomStart.y()).arg(upperEnd.y())));
    QTest::qWait(1600);
    QCOMPARE(list->property("contentY").toReal(), upwardContentY);
}

void QmlControllerTest::largeStreamKeepsEventLoopResponsive()
{
    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));

    // 构造足够长的 SSE 流，并拆成多个延迟网络包。旧实现会在每个 token
    // 到达时完整解析一次 Markdown，心跳定时器会被连续解析挤住。
    QByteArray responseBody;
    const QString token = QStringLiteral(
        "流式 **Markdown** 段落，包含 `inline` 与普通文本。\n\n");
    for (int index = 0; index < 240; ++index) {
        QJsonObject delta;
        delta.insert(QStringLiteral("content"), token);
        QJsonObject choice;
        choice.insert(QStringLiteral("delta"), delta);
        choice.insert(QStringLiteral("finish_reason"), QJsonValue::Null);
        QJsonObject root;
        root.insert(QStringLiteral("choices"), QJsonArray{choice});
        responseBody += QByteArrayLiteral("data: ")
            + QJsonDocument(root).toJson(QJsonDocument::Compact)
            + QByteArrayLiteral("\n\n");
    }
    responseBody += QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}]}\n\n"
        "data: [DONE]\n\n");

    QObject::connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, responseBody]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [this, socket, responseBody]() {
                    if (socket->property("streaming").toBool()) {
                        return;
                    }
                    socket->readAll();
                    socket->setProperty("streaming", true);
                    QByteArray response =
                        "HTTP/1.1 200 OK\r\n"
                        "Content-Type: text/event-stream\r\n"
                        "Connection: close\r\n"
                        "Content-Length: "
                        + QByteArray::number(responseBody.size())
                        + "\r\n\r\n";
                    socket->write(response);

                    constexpr int kChunkCount = 12;
                    socket->setProperty("chunk", 0);
                    auto* sender = new QTimer(socket);
                    sender->setInterval(25);
                    QObject::connect(sender, &QTimer::timeout, socket,
                        [this, socket, sender, responseBody, kChunkCount]() {
                            const int chunk =
                                socket->property("chunk").toInt();
                            const int begin =
                                responseBody.size() * chunk / kChunkCount;
                            const int end =
                                responseBody.size() * (chunk + 1)
                                / kChunkCount;
                            socket->write(responseBody.mid(begin, end - begin));
                            socket->setProperty("chunk", chunk + 1);
                            if (chunk + 1 >= kChunkCount) {
                                sender->stop();
                                socket->disconnectFromHost();
                            }
                        });
                    sender->start();
                });
        });

    QmlChatController controller(
        QDir::temp().filePath(QStringLiteral("nebula-qml-stream-test.json")));
    QVERIFY(controller.applySettings({
        {QStringLiteral("provider"), QStringLiteral("custom")},
        {QStringLiteral("endpoint"),
         QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
             .arg(server.serverPort())},
        {QStringLiteral("model"), QStringLiteral("test-model")},
        {QStringLiteral("systemPrompt"), QStringLiteral("test")},
        {QStringLiteral("stream"), true},
        {QStringLiteral("temperature"), 0.5},
        {QStringLiteral("maxTokens"), 2048},
        {QStringLiteral("markdownRenderer"), QStringLiteral("qml")}
    }));

    int heartbeats = 0;
    QTimer heartbeat;
    heartbeat.setInterval(10);
    connect(&heartbeat, &QTimer::timeout, [&heartbeats]() {
        ++heartbeats;
    });
    heartbeat.start();
    controller.sendMessage(QStringLiteral("请输出长回答"));
    QVERIFY(controller.busy());
    QTRY_VERIFY_WITH_TIMEOUT(!controller.busy(), 5000);
    heartbeat.stop();

    // 合帧后 GUI 线程在整段流式输出期间仍有稳定机会处理定时器和鼠标事件。
    QVERIFY2(heartbeats >= 5,
        qPrintable(QStringLiteral("stream blocked event loop: %1 heartbeats")
                       .arg(heartbeats)));
    auto* model = qobject_cast<QmlMessageModel*>(controller.messagesModel());
    QVERIFY(model);
    QCOMPARE(model->rowCount(), 2);
    QVERIFY(model->data(
        model->index(1, 0), QmlMessageModel::PlainContent)
        .toString().contains(QStringLiteral("普通文本")));
}

void QmlControllerTest::rendersInlineEmphasisAndCodeLines()
{
    const QVariantList blocks = QmlMarkdownBlocks::parse(QStringLiteral(
        "这是 **重点** 和 *强调*，以及 `inlineCode`。\n\n"
        "<mark style=\"background-color:#bfdbfe;color:#111827;\">"
        "彩色高亮</mark>\n\n"
        "```cpp\n"
        "int value = 42;\n"
        "```"));
    QVERIFY(blocks.size() >= 2);
    QVERIFY(blocks.at(0).toMap().value(QStringLiteral("html"))
        .toString().contains(QStringLiteral("<strong")));
    QVERIFY(blocks.at(0).toMap().value(QStringLiteral("html"))
        .toString().contains(QStringLiteral("<em")));
    QVERIFY(blocks.at(1).toMap().value(QStringLiteral("html"))
        .toString().contains(QStringLiteral(
            "<mark style=\"background-color:#bfdbfe;"
            "color:#111827;\">彩色高亮</mark>")));
    QVERIFY(blocks.at(2).toMap().value(QStringLiteral("html"))
        .toString().contains(QStringLiteral("value")));
    QVERIFY(!blocks.at(2).toMap().value(QStringLiteral("html"))
        .toString().contains(QStringLiteral("&lt;span")));
    QCOMPARE(blocks.at(2).toMap().value(QStringLiteral("languageLabel"))
                 .toString(),
             QStringLiteral("C++"));
    QVERIFY(blocks.at(2).toMap().value(QStringLiteral("html"))
        .toString().contains(QStringLiteral("color:")));
}

void QmlControllerTest::rendersRichBlockSemantics()
{
    const QVariantList blocks = QmlMarkdownBlocks::parse(QStringLiteral(
        "# 标题一\n\n"
        "> 普通引用\n"
        "> 第二行\n\n"
        "> [!TIP]\n"
        "> 操作 **已经完成**。\n\n"
        "1. 第一步\n"
        "  - 子项 `a|b`\n"
        "2. [x] 已处理\n\n"
        "| 名称 | 值 |\n"
        "|:---|---:|\n"
        "| `a\\|b` | **42** |\n\n"
        "```javascript\n"
        "const answer = {ok: true, count: 42};\n"
        "```\n\n"
        "$$\n"
        "E = mc^2\n"
        "$$"));

    bool sawQuote = false;
    bool sawAlert = false;
    bool sawList = false;
    bool sawTable = false;
    bool sawJavaScript = false;
    bool sawMath = false;
    QCOMPARE(blocks.first().toMap()
                 .value(QStringLiteral("headingIndex")).toInt(),
             0);
    for (const QVariant& value : blocks) {
        const QVariantMap block = value.toMap();
        const QString type =
            block.value(QStringLiteral("type")).toString();
        if (type == QStringLiteral("quote")) {
            sawQuote = true;
            QVERIFY(block.value(QStringLiteral("html")).toString()
                .contains(QStringLiteral("margin:0;")));
            QVERIFY(!block.value(QStringLiteral("html")).toString()
                .contains(QStringLiteral("margin:0 0 8px 0;")));
        } else if (type == QStringLiteral("alert")) {
            sawAlert = true;
            QCOMPARE(block.value(QStringLiteral("alertKind")).toString(),
                     QStringLiteral("tip"));
            QVERIFY(block.value(QStringLiteral("html")).toString()
                .contains(QStringLiteral("<strong")));
            QVERIFY(block.value(QStringLiteral("html")).toString()
                .contains(QStringLiteral("margin:0;")));
        } else if (type == QStringLiteral("list")) {
            sawList = true;
            QVERIFY(block.value(QStringLiteral("ordered")).toBool());
            const QVariantList items =
                block.value(QStringLiteral("items")).toList();
            QCOMPARE(items.size(), 3);
            QCOMPARE(items.at(0).toMap().value(QStringLiteral("marker"))
                         .toString(),
                     QStringLiteral("1."));
            QCOMPARE(items.at(1).toMap().value(QStringLiteral("level")).toInt(),
                     1);
            QCOMPARE(items.at(2).toMap().value(QStringLiteral("marker"))
                         .toString(),
                     QStringLiteral("☑"));
            QCOMPARE(items.at(2).toMap()
                         .value(QStringLiteral("taskIndex")).toInt(),
                     0);
        } else if (type == QStringLiteral("table")) {
            sawTable = true;
            QCOMPARE(block.value(QStringLiteral("columns")).toInt(), 2);
            QCOMPARE(block.value(QStringLiteral("aligns")).toList().at(1)
                         .toString(),
                     QStringLiteral("right"));
            QVERIFY(block.value(QStringLiteral("rows")).toList().at(0)
                .toMap().value(QStringLiteral("cells")).toList().at(0)
                .toString().contains(QStringLiteral("<code")));
        } else if (type == QStringLiteral("code")) {
            sawJavaScript = true;
            QCOMPARE(block.value(QStringLiteral("language")).toString(),
                     QStringLiteral("javascript"));
            QCOMPARE(block.value(QStringLiteral("languageLabel")).toString(),
                     QStringLiteral("JavaScript"));
            const QString html =
                block.value(QStringLiteral("html")).toString();
            QVERIFY(html.contains(QStringLiteral("const")));
            QVERIFY(html.contains(QStringLiteral("<span")));
            QVERIFY(!html.contains(QStringLiteral("&lt;span")));
        } else if (type == QStringLiteral("math")) {
            sawMath = true;
            QVERIFY(block.value(QStringLiteral("formula")).toString()
                .contains(QStringLiteral("mc^2")));
            QCOMPARE(block.value(QStringLiteral("formulaDisplay")).toString(),
                     QStringLiteral("E = mc²"));
        }
    }
    QVERIFY(sawQuote);
    QVERIFY(sawAlert);
    QVERIFY(sawList);
    QVERIFY(sawTable);
    QVERIFY(sawJavaScript);
    QVERIFY(sawMath);
}

void QmlControllerTest::rendersEditorLocalImageBlock()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath =
        directory.filePath(QStringLiteral("preview.png"));
    QImage image(12, 8, QImage::Format_ARGB32);
    image.fill(Qt::cyan);
    QVERIFY(image.save(imagePath));

    MarkdownRenderer::RenderOptions options;
    options.imagePolicy = MarkdownRenderer::ImagePolicy::AllowLocalFiles;
    options.baseUrl = QUrl::fromLocalFile(
        directory.path() + QLatin1Char('/'));
    const QVariantList blocks = QmlMarkdownBlocks::parse(
        QStringLiteral("![预览图](preview.png \"图片标题\")"),
        options);
    QCOMPARE(blocks.size(), 1);
    const QVariantMap block = blocks.first().toMap();
    QCOMPARE(block.value(QStringLiteral("type")).toString(),
             QStringLiteral("image"));
    QCOMPARE(QUrl(block.value(QStringLiteral("source")).toString())
                 .toLocalFile(),
             QFileInfo(imagePath).canonicalFilePath());
    QCOMPARE(block.value(QStringLiteral("alt")).toString(),
             QStringLiteral("预览图"));
    QCOMPARE(block.value(QStringLiteral("caption")).toString(),
             QStringLiteral("图片标题"));

    const QString embedded =
        QStringLiteral(
            "data:image/png;base64,"
            "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwC"
            "AAAAC0lEQVR42mP8/x8AAusB9Y9Z4QAAAABJRU5ErkJggg==");
    options.imagePolicy =
        MarkdownRenderer::ImagePolicy::AllowLocalFilesAndData;
    const QVariantList embeddedBlocks = QmlMarkdownBlocks::parse(
        QStringLiteral("![Base64](%1)").arg(embedded),
        options);
    QCOMPARE(embeddedBlocks.size(), 1);
    QCOMPARE(
        embeddedBlocks.first().toMap()
            .value(QStringLiteral("type")).toString(),
        QStringLiteral("image"));
    QCOMPARE(
        embeddedBlocks.first().toMap()
            .value(QStringLiteral("source")).toString(),
        embedded);

    const QVariantList stripped = QmlMarkdownBlocks::parse(
        QStringLiteral("![预览图](preview.png)"));
    QCOMPARE(stripped.size(), 1);
    QVERIFY(stripped.first().toMap().value(QStringLiteral("type"))
        .toString() != QStringLiteral("image"));
}

void QmlControllerTest::preservesExplicitHeadingNumbers()
{
    const QVariantList headings = QmlMarkdownBlocks::parse(QStringLiteral(
        "## 1. 一句话解释\n\n"
        "## 2. 定标是什么\n\n"
        "## 10. 更新记录"));
    QCOMPARE(headings.size(), 3);
    QStringList expected = {
        QStringLiteral("1. 一句话解释"),
        QStringLiteral("2. 定标是什么"),
        QStringLiteral("10. 更新记录")
    };
    for (int index = 0; index < headings.size(); ++index) {
        const QVariantMap block = headings.at(index).toMap();
        const QString html =
            block.value(QStringLiteral("html")).toString();
        QCOMPARE(
            block.value(QStringLiteral("type")).toString(),
            QStringLiteral("heading"));
        QVERIFY2(
            !html.contains(QStringLiteral("<ol")),
            qPrintable(html));
        QVERIFY2(
            html.contains(expected.at(index)),
            qPrintable(html));
    }

    const QVariantList orderedList = QmlMarkdownBlocks::parse(
        QStringLiteral("2. 第二项\n3. 第三项"));
    QVERIFY(!orderedList.isEmpty());
    const QVariantMap listBlock = orderedList.first().toMap();
    QCOMPARE(
        listBlock.value(QStringLiteral("type")).toString(),
        QStringLiteral("list"));
    const QVariantList items =
        listBlock.value(QStringLiteral("items")).toList();
    QCOMPARE(items.size(), 2);
    QCOMPARE(
        items.at(0).toMap().value(QStringLiteral("marker")).toString(),
        QStringLiteral("2."));
    QCOMPARE(
        items.at(1).toMap().value(QStringLiteral("marker")).toString(),
        QStringLiteral("3."));
}

void QmlControllerTest::parsesNativeDiagramsAndCharts()
{
    const QString markdown = QStringLiteral(
        "```flowchart\n"
        "flowchart TD\n"
        "  A[开始] --> B{检查数据}\n"
        "  B -->|通过| C[生成报告]\n"
        "  B -->|失败| D[修正输入]\n"
        "```\n\n"
        "```mindmap\n"
        "# 项目规划\n"
        "## 调研\n"
        "- 用户需求\n"
        "- 技术方案\n"
        "## 实现\n"
        "- 原生绘图\n"
        "```\n\n"
        "```echarts\n"
        "{\"title\":{\"text\":\"统计\"},"
        "\"xAxis\":{\"data\":[\"一月\",\"二月\"]},"
        "\"series\":[{\"name\":\"数量\",\"type\":\"bar\","
        "\"data\":[12,18]},{\"name\":\"趋势\",\"type\":\"line\","
        "\"data\":[10,20]}]}\n"
        "```\n\n"
        "```echarts\n"
        "{\"series\":[{\"type\":\"pie\","
        "\"data\":[{\"name\":\"完成\",\"value\":3},"
        "{\"name\":\"待办\",\"value\":2}]}]}\n"
        "```\n\n"
        "```mermaid\n"
        "sequenceDiagram\n"
        "  Alice->>Bob: 暂不支持的原生子集\n"
        "```");
    const QVariantList blocks = QmlMarkdownBlocks::parse(markdown);
    QCOMPARE(blocks.size(), 5);

    const QVariantMap flowchart = blocks.at(0).toMap();
    QCOMPARE(
        flowchart.value(QStringLiteral("type")).toString(),
        QStringLiteral("diagram"));
    QCOMPARE(
        flowchart.value(QStringLiteral("diagramType")).toString(),
        QStringLiteral("flowchart"));
    QCOMPARE(
        flowchart.value(QStringLiteral("nodes")).toList().size(), 4);
    QCOMPARE(
        flowchart.value(QStringLiteral("edges")).toList().size(), 3);

    const QVariantMap mindmap = blocks.at(1).toMap();
    QCOMPARE(
        mindmap.value(QStringLiteral("diagramType")).toString(),
        QStringLiteral("mindmap"));
    QCOMPARE(
        mindmap.value(QStringLiteral("nodes")).toList().size(), 6);
    QVERIFY(mindmap.value(
        QStringLiteral("canvasWidth")).toReal() > 400);

    const QVariantMap cartesian = blocks.at(2).toMap();
    QCOMPARE(
        cartesian.value(QStringLiteral("type")).toString(),
        QStringLiteral("chart"));
    QCOMPARE(
        cartesian.value(QStringLiteral("chartType")).toString(),
        QStringLiteral("cartesian"));
    QCOMPARE(
        cartesian.value(QStringLiteral("series")).toList().size(), 2);

    const QVariantMap pie = blocks.at(3).toMap();
    QCOMPARE(
        pie.value(QStringLiteral("chartType")).toString(),
        QStringLiteral("pie"));
    QCOMPARE(
        pie.value(QStringLiteral("series")).toList().first()
            .toMap().value(QStringLiteral("data")).toList().size(),
        2);

    QCOMPARE(
        blocks.at(4).toMap().value(QStringLiteral("type")).toString(),
        QStringLiteral("code"));
}

void QmlControllerTest::typesetsDisplayMathWithoutWebEngine()
{
    const QVariantList formulaBlocks = QmlMarkdownBlocks::parse(
        QStringLiteral(
            "$$\n"
            "\\frac{a+b}{c} + \\sqrt{x_1^2+y^2}"
            " + \\sum_{i=1}^{n} i\n"
            "$$\n\n"
            "\\[\n"
            "\\begin{pmatrix}a&b\\\\c&d\\end{pmatrix}\n"
            "\\]\n\n"
            "$$E=mc^2$$"));
    QStringList parsedFormulas;
    for (const QVariant& value : formulaBlocks) {
        parsedFormulas.append(
            value.toMap().value(QStringLiteral("formula")).toString());
    }
    QVERIFY2(
        formulaBlocks.size() == 3,
        qPrintable(parsedFormulas.join(QStringLiteral(" | "))));
    for (const QVariant& value : formulaBlocks) {
        const QVariantMap block = value.toMap();
        QCOMPARE(
            block.value(QStringLiteral("type")).toString(),
            QStringLiteral("math"));
        QVERIFY(block.value(
            QStringLiteral("formulaWidth")).toInt() > 0);
        QVERIFY(block.value(
            QStringLiteral("formulaHeight")).toInt() > 0);
        const QByteArray encoded =
            block.value(QStringLiteral("formulaSvgLight"))
                .toString().toLatin1();
        const QString svg = QString::fromUtf8(
            QByteArray::fromBase64(encoded));
        QVERIFY2(
            svg.startsWith(QStringLiteral("<svg")),
            qPrintable(svg.left(120)));
        QVERIFY(svg.contains(QStringLiteral("<text")));
    }

    const QByteArray firstFormula = QByteArray::fromBase64(
        formulaBlocks.first().toMap()
            .value(QStringLiteral("formulaSvgLight"))
            .toString().toLatin1());
    const QString firstSvg = QString::fromUtf8(firstFormula);
    QVERIFY(firstSvg.contains(QStringLiteral("<rect")));
    QVERIFY(firstSvg.contains(QStringLiteral("<path")));

    const QString matrixSvg = QString::fromUtf8(QByteArray::fromBase64(
        formulaBlocks.at(1).toMap()
            .value(QStringLiteral("formulaSvgLight"))
            .toString().toLatin1()));
    QVERIFY(matrixSvg.contains(QStringLiteral(">a</text>")));
    QVERIFY(matrixSvg.contains(QStringLiteral(">d</text>")));
}

void QmlControllerTest::exposesThemesAndBackgroundVariants()
{
    QmlChatController controller(
        QDir::temp().filePath(QStringLiteral("nebula-qml-theme-test.json")));
    QVERIFY(controller.themes().size() >= 21);
    QVERIFY(controller.applySettings({
        {QStringLiteral("provider"), QStringLiteral("ollama")},
        {QStringLiteral("endpoint"),
         QStringLiteral("http://localhost:11434/v1/chat/completions")},
        {QStringLiteral("model"), QStringLiteral("qwen2.5-coder:7b")},
        {QStringLiteral("systemPrompt"), QStringLiteral("test")},
        {QStringLiteral("stream"), true},
        {QStringLiteral("temperature"), 0.5},
        {QStringLiteral("maxTokens"), 2048},
        {QStringLiteral("markdownRenderer"), QStringLiteral("md4c")}
    }));

    controller.selectTheme(QStringLiteral("synthwave-bg-img"));
    QCOMPARE(controller.currentThemeId(), QStringLiteral("synthwave-bg-img"));
    QVERIFY(controller.hasBackgroundImage());
    const QString backgroundSource = controller.backgroundImageSource();
    QVERIFY(backgroundSource.startsWith(QStringLiteral("qrc:/themes/backgrounds/"))
        || backgroundSource.startsWith(QStringLiteral("file:")));
    if (backgroundSource.startsWith(QStringLiteral("file:"))) {
        QVERIFY(QFileInfo::exists(
            QUrl(backgroundSource).toLocalFile()));
    }
    QVERIFY(controller.themeColors().value(
        QStringLiteral("appAccent")).value<QColor>().isValid());
}

void QmlControllerTest::cleanupTestCase()
{
    QFile::remove(QDir::temp().filePath(
        QStringLiteral("nebula-qml-theme-test.json")));
    QFile::remove(QDir::temp().filePath(
        QStringLiteral("nebula-qml-stream-test.json")));
}

QTEST_MAIN(QmlControllerTest)

#include "tst_qmlcontroller.moc"


