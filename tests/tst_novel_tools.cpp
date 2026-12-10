#include "novel/NovelToolBridge.h"

#include <nebula/novel/NovelProject.h>

#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

class NovelToolBridgeTest final : public QObject
{
    Q_OBJECT

private slots:
    void exposesAndExecutesSandboxTools();
};

void NovelToolBridgeTest::exposesAndExecutesSandboxTools()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    Nebula::Novel::Project project;
    QString error;
    QVERIFY2(
        project.create(
            directory.filePath(QStringLiteral("novel")),
            QStringLiteral("Test Novel"),
            QStringLiteral("A test premise."),
            QStringLiteral("mystery"),
            QStringLiteral("adult"),
            QStringLiteral("80k"),
            &error),
        qPrintable(error));
    QVERIFY2(project.beginRun(&error), qPrintable(error));

    NovelToolBridge bridge(&project);
    QVERIFY(bridge.isAvailable());
    QVERIFY(bridge.handles(QStringLiteral("novel_search")));
    const QVector<ChatToolSpec> specs = bridge.toolSpecs();
    QVERIFY(specs.size() >= 7);
    bool foundStage = false;
    for (const ChatToolSpec& spec : specs) {
        if (spec.name == QStringLiteral("novel_stage_note")) {
            foundStage = true;
            QVERIFY(spec.parameters.contains(QStringLiteral("properties")));
        }
    }
    QVERIFY(foundStage);

    ChatToolCall call;
    call.id = QStringLiteral("call_search");
    call.name = QStringLiteral("novel_search");
    QJsonObject searchArguments;
    searchArguments.insert(
        QStringLiteral("query"),
        QStringLiteral(
            "原始构想 故事承诺 世界规则 主线 章节大纲"));
    searchArguments.insert(QStringLiteral("limit"), 20);
    const ChatToolResult searchResult =
        bridge.execute(call, searchArguments);
    QVERIFY(!searchResult.error);
    QVERIFY(searchResult.content.contains(
        QStringLiteral("01_构思/原始构想.md")));

    call.id = QStringLiteral("call_1");
    call.name = QStringLiteral("novel_stage_note");
    QJsonObject arguments;
    arguments.insert(
        QStringLiteral("path"),
        QStringLiteral("02_人物/林遥.md"));
    arguments.insert(
        QStringLiteral("content"),
        QStringLiteral(
            "---\n"
            "type: character\n"
            "status: canon\n"
            "---\n\n"
            "# 林遥\n\n"
            "林遥调查旧航线。\n"));
    const ChatToolResult result = bridge.execute(call, arguments);
    QVERIFY(!result.error);
    QVERIFY(result.content.contains(QStringLiteral("staged")));
    QCOMPARE(project.stagedFiles().size(), 1);

    call.id = QStringLiteral("call_2");
    call.name = QStringLiteral("novel_list_stage");
    const ChatToolResult listed = bridge.execute(call, {});
    QVERIFY(!listed.error);
    QVERIFY(listed.content.contains(QStringLiteral("02_人物/林遥.md")));
}

QTEST_MAIN(NovelToolBridgeTest)

#include "tst_novel_tools.moc"
