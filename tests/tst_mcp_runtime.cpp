#include <nebula/mcp/McpRuntime.h>
#include <nebula/skills/SkillRuntime.h>

#include "McpToolBridge.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#include <algorithm>

namespace {
void writeFile(const QString& path, const QByteArray& content)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return;
    }
    file.write(content);
}
} // namespace

class McpRuntimeTest final : public QObject
{
    Q_OBJECT

private slots:
    void persistsServerConfiguration();
    void connectsDiscoversAndCallsTool();
    void bridgesModelToolCalls();
    void readsSkillReferencesThroughTool();
};

void McpRuntimeTest::persistsServerConfiguration()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configuration =
        directory.filePath(QStringLiteral("extensions/mcp.json"));

    Nebula::Mcp::Runtime runtime(configuration);
    Nebula::Mcp::ServerDefinition server;
    server.id = QStringLiteral("local-tools");
    server.name = QStringLiteral("Local Tools");
    server.command = QStringLiteral("server-command");
    server.arguments = QStringList{
        QStringLiteral("--stdio"),
        QStringLiteral("--readonly")
    };
    server.environment.insert(
        QStringLiteral("MODE"), QStringLiteral("test"));
    QString error;
    QVERIFY2(
        runtime.upsertServer(server, &error),
        qPrintable(error));
    QVERIFY2(
        runtime.setToolPermission(
            server.id, QStringLiteral("echo"),
            Nebula::Mcp::ToolPermission::Allow, &error),
        qPrintable(error));
    QVERIFY(runtime.setEnabled(
        server.id, false, &error));

    Nebula::Mcp::Runtime restored(configuration);
    QVERIFY2(restored.load(&error), qPrintable(error));
    const Nebula::Mcp::ServerDefinition* loaded =
        restored.find(server.id);
    QVERIFY(loaded);
    QCOMPARE(loaded->name, server.name);
    QCOMPARE(loaded->arguments, server.arguments);
    QCOMPARE(
        loaded->environment.value(QStringLiteral("MODE")),
        QStringLiteral("test"));
    QVERIFY(!loaded->enabled);
    QCOMPARE(
        loaded->toolPermissions.value(
            QStringLiteral("echo")),
        Nebula::Mcp::ToolPermission::Allow);
    QVERIFY(!restored.connectServer(server.id, &error));
    QVERIFY(!error.isEmpty());

    QVERIFY2(
        restored.removeServer(server.id, &error),
        qPrintable(error));
    QVERIFY(!restored.find(server.id));
}

void McpRuntimeTest::connectsDiscoversAndCallsTool()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QString executable = QDir(
        QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("nebula_mock_mcp_server"));
#ifdef Q_OS_WIN
    executable += QStringLiteral(".exe");
#endif
    QVERIFY2(
        QFileInfo::exists(executable),
        qPrintable(executable));

    Nebula::Mcp::Runtime runtime(
        directory.filePath(QStringLiteral("mcp.json")));
    Nebula::Mcp::ServerDefinition server;
    server.id = QStringLiteral("mock");
    server.name = QStringLiteral("Mock MCP");
    server.command = executable;
    QString error;
    QVERIFY2(
        runtime.upsertServer(server, &error),
        qPrintable(error));
    QVERIFY2(
        runtime.connectServer(server.id, &error),
        qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(
        runtime.isConnected(server.id), 5000);

    const QVector<Nebula::Mcp::ToolDefinition> tools =
        runtime.tools(server.id);
    QCOMPARE(tools.size(), 1);
    QCOMPARE(tools.first().name, QStringLiteral("echo"));
    QVERIFY(tools.first().readOnly);

    bool callFinished = false;
    Nebula::Mcp::ToolCallResult callResult;
    connect(
        &runtime, &Nebula::Mcp::Runtime::toolCallFinished,
        this,
        [&callFinished, &callResult](
            const QString&,
            const QString&,
            const QString&,
            const Nebula::Mcp::ToolCallResult& result) {
            callFinished = true;
            callResult = result;
        });
    QJsonObject arguments;
    arguments.insert(
        QStringLiteral("message"), QStringLiteral("hello"));
    QVERIFY(!runtime.callTool(
        server.id, QStringLiteral("echo"), arguments,
        3000, &error).isEmpty());
    QTRY_VERIFY_WITH_TIMEOUT(callFinished, 5000);
    QVERIFY2(callResult.success, qPrintable(callResult.error));
    QCOMPARE(
        callResult.result
            .value(QStringLiteral("content"))
            .toArray()
            .first()
            .toObject()
            .value(QStringLiteral("text"))
            .toString(),
        QStringLiteral("{\"message\":\"hello\"}"));

    runtime.disconnectServer(server.id);
    QCOMPARE(
        runtime.connectionState(server.id),
        Nebula::Mcp::ConnectionState::Stopped);
}

void McpRuntimeTest::bridgesModelToolCalls()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QString executable = QDir(
        QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("nebula_mock_mcp_server"));
#ifdef Q_OS_WIN
    executable += QStringLiteral(".exe");
#endif
    QVERIFY(QFileInfo::exists(executable));

    Nebula::Mcp::Runtime runtime(
        directory.filePath(QStringLiteral("mcp.json")));
    Nebula::Mcp::ServerDefinition server;
    server.id = QStringLiteral("mock");
    server.name = QStringLiteral("Mock MCP");
    server.command = executable;
    QString error;
    QVERIFY2(runtime.upsertServer(server, &error), qPrintable(error));
    QVERIFY2(
        runtime.connectServer(server.id, &error),
        qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(runtime.isConnected(server.id), 5000);

    McpToolBridge bridge(&runtime);
    bridge.refresh();
    const QVector<ChatToolSpec> specs = bridge.toolSpecs();
    QCOMPARE(specs.size(), 1);

    QString approvedId;
    bool allow = true;
    int approvalCount = 0;
    connect(
        &bridge, &McpToolBridge::approvalRequested,
        &bridge,
        [&](const ChatToolCall& call,
            const QJsonObject&,
            const McpToolBinding&) {
            ++approvalCount;
            approvedId = call.id;
            QTimer::singleShot(0, &bridge, [&bridge, call, &allow] {
                bridge.resolveApproval(call.id, allow);
            });
        });
    bool finished = false;
    QVector<ChatToolResult> results;
    connect(
        &bridge, &McpToolBridge::finished,
        &bridge,
        [&](const QVector<ChatToolResult>& values) {
            finished = true;
            results = values;
        });
    ChatToolCall call;
    call.id = QStringLiteral("call_1");
    call.name = specs.first().name;
    call.arguments = QStringLiteral("{\"message\":\"hello\"}");
    bridge.execute(ChatToolCalls{call});
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(approvedId, call.id);
    QCOMPARE(approvalCount, 1);
    QCOMPARE(results.size(), 1);
    QVERIFY(!results.first().error);
    QVERIFY(results.first().content.contains(
        QStringLiteral("hello")));

    finished = false;
    allow = false;
    call.id = QStringLiteral("call_2");
    bridge.execute(ChatToolCalls{call});
    QTRY_VERIFY_WITH_TIMEOUT(finished, 3000);
    QCOMPARE(results.size(), 1);
    QVERIFY(results.first().error);
    QVERIFY(results.first().content.contains(
        QStringLiteral("拒绝")));

    QVERIFY2(
        runtime.setToolPermission(
            server.id, QStringLiteral("echo"),
            Nebula::Mcp::ToolPermission::Allow, &error),
        qPrintable(error));
    finished = false;
    call.id = QStringLiteral("call_3");
    bridge.execute(ChatToolCalls{call});
    QTRY_VERIFY_WITH_TIMEOUT(finished, 3000);
    QVERIFY(!results.first().error);
    QCOMPARE(approvalCount, 2);

    QVERIFY2(
        runtime.setToolPermission(
            server.id, QStringLiteral("echo"),
            Nebula::Mcp::ToolPermission::Deny, &error),
        qPrintable(error));
    finished = false;
    call.id = QStringLiteral("call_4");
    bridge.execute(ChatToolCalls{call});
    QTRY_VERIFY_WITH_TIMEOUT(finished, 3000);
    QVERIFY(results.first().error);
    QVERIFY(results.first().content.contains(
        QStringLiteral("策略")));
    QCOMPARE(approvalCount, 2);
}

void McpRuntimeTest::readsSkillReferencesThroughTool()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString skillDirectory =
        directory.filePath(QStringLiteral("skills/reviewer"));
    QDir().mkpath(
        QDir(skillDirectory).filePath(QStringLiteral("references")));
    QJsonObject manifest;
    manifest.insert(QStringLiteral("schemaVersion"), 1);
    manifest.insert(QStringLiteral("id"), QStringLiteral("reviewer"));
    manifest.insert(QStringLiteral("name"), QStringLiteral("Reviewer"));
    manifest.insert(QStringLiteral("version"), QStringLiteral("1.0.0"));
    writeFile(
        QDir(skillDirectory).filePath(QStringLiteral("manifest.json")),
        QJsonDocument(manifest).toJson(QJsonDocument::Compact));
    writeFile(
        QDir(skillDirectory).filePath(QStringLiteral("SKILL.md")),
        QByteArrayLiteral(
            "# Reviewer\n\nRead references/checklist.md when needed."));
    writeFile(
        QDir(skillDirectory).filePath(
            QStringLiteral("references/checklist.md")),
        QByteArrayLiteral("# Checklist\n\nVerify each step."));

    Nebula::Skills::Runtime skillRuntime(
        directory.filePath(QStringLiteral("skills")),
        directory.filePath(QStringLiteral("user")),
        directory.filePath(QStringLiteral("enabled.json")));
    QString error;
    QVERIFY2(skillRuntime.refresh({}, &error), qPrintable(error));
    QVERIFY(skillRuntime.setEnabled(
        QStringLiteral("reviewer"), true, &error));

    Nebula::Mcp::Runtime mcpRuntime(
        directory.filePath(QStringLiteral("mcp.json")));
    McpToolBridge bridge(&mcpRuntime, nullptr, &skillRuntime);
    bridge.refresh();
    const auto specs = bridge.toolSpecs();
    QVERIFY(std::any_of(
        specs.cbegin(), specs.cend(),
        [](const ChatToolSpec& spec) {
            return spec.name == QStringLiteral("nebula_skill_read");
        }));

    bool finished = false;
    QVector<ChatToolResult> results;
    connect(
        &bridge, &McpToolBridge::finished,
        &bridge, [&](const QVector<ChatToolResult>& values) {
            finished = true;
            results = values;
        });
    ChatToolCall call;
    call.id = QStringLiteral("skill_call");
    call.name = QStringLiteral("nebula_skill_read");
    call.arguments = QStringLiteral(
        "{\"skill\":\"reviewer\","
        "\"path\":\"references/checklist.md\"}");
    bridge.execute(ChatToolCalls{call});
    QTRY_VERIFY_WITH_TIMEOUT(finished, 3000);
    QCOMPARE(results.size(), 1);
    QVERIFY(!results.first().error);
    QVERIFY(results.first().content.contains(
        QStringLiteral("Verify each step.")));
}

QTEST_MAIN(McpRuntimeTest)

#include "tst_mcp_runtime.moc"
