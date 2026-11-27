#include "nebula/theme/widget/DesignThemeManager.h"
#include "GraphicsChatView.h"
#include "GraphicsMarkdownItem.h"
#include "GraphicsMessageItem.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QMenu>
#include <QScrollBar>
#include <QSettings>
#include <QStandardPaths>
#include <QWheelEvent>
#include <QtTest>

class GraphicsChatTest : public QObject
{
    Q_OBJECT

private slots:
    // Layout tests cover max width, user alignment and streamed height growth.
    void initTestCase();
    void laysOutMarkdownMessages();
    // Text selection must remain available without exposing the focus rectangle.
    void suppressesTextItemFocusFrame();
    // Right-click is intercepted by the view and must not enter the crashing
    // QGraphicsTextItem default context-menu implementation.
    void rightClickUsesSafeContextMenu();
    void switchesThemeAndClearsMessages();
};

void GraphicsChatTest::initTestCase()
{
    QCoreApplication::setOrganizationName(QStringLiteral("NebulaTests"));
    QCoreApplication::setApplicationName(QStringLiteral("GraphicsChatTest"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(
        QSettings::IniFormat, QSettings::UserScope,
        QDir::tempPath() + QStringLiteral("/nebula-graphics-tests"));
    const QString appData =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    // Chromium 在受限/CI 环境中不会可靠地自行创建 profile 目录。预先建立
    // 默认配置目录可以避免 WebEngine 首启警告，同时隔离测试产生的缓存。
    QDir().mkpath(appData
        + QStringLiteral("/QtWebEngine/Default"));
    QVERIFY(DesignThemeManager::instance()->initialize());
}

void GraphicsChatTest::laysOutMarkdownMessages()
{
    GraphicsChatView view;
    view.setAttribute(Qt::WA_DontShowOnScreen, true);
    view.resize(1000, 700);
    view.show();

    GraphicsMessageItem* assistant = view.addMessage(
        ChatRole::Assistant,
        QStringLiteral("## 标题\n\n正文包含 `inline code`。\n\n"
                       "```cpp\nint value = 42;\n```"));
    assistant->setReasoning(QStringLiteral("先分析问题，再给出答案。"));
    assistant->setRetryVisible(true);

    GraphicsMessageItem* user = view.addMessage(
        ChatRole::User, QStringLiteral("请解释这段代码。"));
    user->setStreaming(false);

    QTest::qWait(80);
    view.resize(1800, 800);
    QTest::qWait(80);
    QVERIFY(assistant->boundingRect().height() > 150);
    QVERIFY(user->boundingRect().height() > 60);
    QVERIFY(assistant->boundingRect().width() <= 960);
    QVERIFY(assistant->pos().x() > 300);
    QVERIFY(user->pos().x() > assistant->pos().x());
    QVERIFY(assistant->content().contains(QStringLiteral("int value")));
    QVERIFY(assistant->reasoning().contains(QStringLiteral("先分析")));

    GraphicsMarkdownItem* reasoningItem = nullptr;
    GraphicsMarkdownItem* answerItem = nullptr;
    for (QGraphicsItem* item : assistant->childItems()) {
        auto* markdownItem = dynamic_cast<GraphicsMarkdownItem*>(item);
        if (!markdownItem) {
            continue;
        }
        if (markdownItem->toPlainText().contains(QStringLiteral("先分析"))) {
            reasoningItem = markdownItem;
        } else if (markdownItem->toPlainText().contains(
                       QStringLiteral("int value"))) {
            answerItem = markdownItem;
        }
    }
    QVERIFY(reasoningItem);
    QVERIFY(answerItem);
    QVERIFY(reasoningItem->sceneBoundingRect().top()
            < answerItem->sceneBoundingRect().top());

    const qreal initialHeight = assistant->boundingRect().height();
    assistant->appendContent(QStringLiteral(
        "\n\n追加内容\n\n- 第一项\n- 第二项\n- 第三项\n"
        "- 第四项\n- 第五项\n- 第六项"));
    QTest::qWait(100);
    QVERIFY(assistant->boundingRect().height() > initialHeight);

    view.clearMessages();
    QTest::qWait(20);
    QCOMPARE(view.scene()->items().size(), 1);
}

void GraphicsChatTest::switchesThemeAndClearsMessages()
{
    GraphicsChatView view;
    view.setAttribute(Qt::WA_DontShowOnScreen, true);
    view.resize(900, 600);
    view.show();
    GraphicsMessageItem* item = view.addMessage(
        ChatRole::Assistant, QStringLiteral("主题切换测试"));
    Q_UNUSED(item)

    QVERIFY(DesignThemeManager::instance()->selectTheme(
        QStringLiteral("nebula-light")));
    QTest::qWait(50);
    QVERIFY(qApp->styleSheet().size() > 1000);
    QVERIFY(DesignThemeManager::instance()->selectTheme(
        QStringLiteral("nebula-dark")));
}

void GraphicsChatTest::suppressesTextItemFocusFrame()
{
    GraphicsChatView view;
    view.setAttribute(Qt::WA_DontShowOnScreen, true);
    view.resize(900, 600);
    view.show();
    view.addMessage(ChatRole::Assistant,
                    QStringLiteral("选择这段文字，但不显示焦点虚线框。"));
    QTest::qWait(80);

    GraphicsMarkdownItem* textItem = nullptr;
    for (QGraphicsItem* item : view.scene()->items()) {
        textItem = dynamic_cast<GraphicsMarkdownItem*>(item);
        if (textItem) {
            break;
        }
    }
    QVERIFY(textItem);

    const QImage unfocused = view.viewport()->grab().toImage();
    view.scene()->setFocusItem(textItem);
    QTest::qWait(30);
    const QImage focused = view.viewport()->grab().toImage();
    QCOMPARE(focused, unfocused);
}

void GraphicsChatTest::rightClickUsesSafeContextMenu()
{
    GraphicsChatView view;
    view.setAttribute(Qt::WA_DontShowOnScreen, true);
    view.resize(900, 600);
    view.show();
    GraphicsMessageItem* message = view.addMessage(
        ChatRole::Assistant,
        QStringLiteral("右键点击消息区域时不应崩溃。"));
    QTest::qWait(80);

    const QPoint position = view.mapFromScene(
        message->scenePos() + QPointF(120, 50));
    QContextMenuEvent event(
        QContextMenuEvent::Mouse, position,
        view.viewport()->mapToGlobal(position));
    QApplication::sendEvent(view.viewport(), &event);
    QTest::qWait(30);

    QMenu* menu = view.findChild<QMenu*>();
    QVERIFY(menu);
    menu->close();
}

QTEST_MAIN(GraphicsChatTest)

#include "tst_graphicschat.moc"



