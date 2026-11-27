#include "nebula/plugin/PluginManager.h"
#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/markdown/MarkdownRuntime.h"
#include "nebula/provider/ProviderRuntime.h"
#include "nebula/tool/ProcessToolRuntime.h"

#include <QFileInfo>
#include <QTcpServer>
#include <QTcpSocket>
#include <QtTest>

namespace {
QByteArray httpResponse(const QByteArray& body)
{
    QByteArray response =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/event-stream\r\n"
        "Connection: close\r\n"
        "Content-Length: "
        + QByteArray::number(body.size())
        + "\r\n\r\n";
    response += body;
    return response;
}

class RecordingHost final : public Nebula::Plugin::IChatProviderHost
{
public:
    void providerStarted() override { started = true; }
    void providerContentDelta(const QString& text) override
    {
        content += text;
    }
    void providerReasoningDelta(const QString& text) override
    {
        reasoning += text;
    }
    void providerCompleted(const QString& reason) override
    {
        completed = true;
        finishReason = reason;
    }
    void providerFailed(const QString& message) override
    {
        failed = true;
        error = message;
    }
    void providerCanceled() override { canceled = true; }

    bool started = false;
    bool completed = false;
    bool failed = false;
    bool canceled = false;
    QString content;
    QString reasoning;
    QString finishReason;
    QString error;
};
}

class PluginManagerTest : public QObject
{
    Q_OBJECT

private slots:
    void loadsProviderPluginAndStreams();
    void providerRuntimePrefersPluginAndCanFallback();
    void markdownRuntimeLoadsPluginAndInstallsHook();
    void processToolPluginCompletesIsolatedInvocation();
};

void PluginManagerTest::loadsProviderPluginAndStreams()
{
    const QString pluginPath =
        qEnvironmentVariable("NEBULA_PROVIDER_PLUGIN_PATH");
    QVERIFY2(!pluginPath.isEmpty() && QFileInfo::exists(pluginPath),
        "NEBULA_PROVIDER_PLUGIN_PATH does not point to the plugin");

    Nebula::Plugin::PluginManager manager;
    QString error;
    QVERIFY2(manager.scanProviders(
                 QFileInfo(pluginPath).absolutePath(), &error),
        qPrintable(error));
    const QVector<Nebula::Plugin::ProviderPluginInfo> providers =
        manager.availableProviders();
    QCOMPARE(providers.size(), 1);
    QCOMPARE(providers.first().id, QStringLiteral("openai-compatible"));
    QCOMPARE(providers.first().apiVersion,
             Nebula::Plugin::kProviderApiVersion);
    QVERIFY(!providers.first().loaded);

    auto* provider = manager.loadProvider(
        QStringLiteral("openai-compatible"), &error);
    QVERIFY2(provider, qPrintable(error));
    QVERIFY(manager.isLoaded(QStringLiteral("openai-compatible")));
    QVERIFY(provider->descriptor().suggestedModels.contains(
        QStringLiteral("deepseek-chat")));

    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    const QByteArray payload = QByteArrayLiteral(
        "data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"plan \"},"
        "\"finish_reason\":null}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"plugin \"},"
        "\"finish_reason\":null}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"works\"},"
        "\"finish_reason\":\"stop\"}]}\n\n"
        "data: [DONE]\n\n");
    const QByteArray response = httpResponse(payload);
    connect(&server, &QTcpServer::newConnection, &server,
        [this, &server, response]() {
            QTcpSocket* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket,
                [socket, response]() {
                    if (socket->property("responded").toBool()) {
                        return;
                    }
                    socket->setProperty("responded", true);
                    socket->readAll();
                    socket->write(response);
                    socket->flush();
                });
        });

    RecordingHost host;
    Nebula::Plugin::ProviderRequest request;
    request.endpoint = QUrl(
        QStringLiteral("http://127.0.0.1:%1/v1/chat/completions")
            .arg(server.serverPort()));
    request.model = QStringLiteral("test-model");
    request.messages.append({
        Nebula::Plugin::ProviderRole::User,
        QStringLiteral("hello")
    });
    QVERIFY(provider->send(request, &host));
    QTRY_VERIFY_WITH_TIMEOUT(host.completed || host.failed, 3000);
    QVERIFY2(!host.failed, qPrintable(host.error));
    QVERIFY(host.started);
    QCOMPARE(host.reasoning, QStringLiteral("plan "));
    QCOMPARE(host.content, QStringLiteral("plugin works"));
    QCOMPARE(host.finishReason, QStringLiteral("stop"));
    QVERIFY(!provider->isBusy());
}

void PluginManagerTest::providerRuntimePrefersPluginAndCanFallback()
{
    const QString pluginPath =
        qEnvironmentVariable("NEBULA_PROVIDER_PLUGIN_PATH");
    const QByteArray pluginDirectory =
        QFileInfo(pluginPath).absolutePath().toUtf8();
    const QByteArray previousDirectory =
        qgetenv("NEBULA_PROVIDER_PLUGIN_DIR");
    qputenv("NEBULA_PROVIDER_PLUGIN_DIR", pluginDirectory);
    qunsetenv("NEBULA_DISABLE_PROVIDER_PLUGINS");

    {
        ProviderRuntime runtime(QCoreApplication::applicationDirPath());
        QVERIFY(runtime.usesPlugin());
        QCOMPARE(runtime.activeProviderId(),
                 QStringLiteral("openai-compatible"));
    }

    qputenv("NEBULA_DISABLE_PROVIDER_PLUGINS", QByteArrayLiteral("1"));
    {
        ProviderRuntime runtime(QCoreApplication::applicationDirPath());
        QVERIFY(!runtime.usesPlugin());
        QCOMPARE(runtime.activeBackendName(),
                 QStringLiteral("内置 ChatClient"));
    }
    qunsetenv("NEBULA_DISABLE_PROVIDER_PLUGINS");
    if (previousDirectory.isEmpty()) {
        qunsetenv("NEBULA_PROVIDER_PLUGIN_DIR");
    } else {
        qputenv("NEBULA_PROVIDER_PLUGIN_DIR", previousDirectory);
    }
}

void PluginManagerTest::markdownRuntimeLoadsPluginAndInstallsHook()
{
    const QString pluginPath =
        qEnvironmentVariable("NEBULA_MARKDOWN_PLUGIN_PATH");
    QVERIFY2(!pluginPath.isEmpty() && QFileInfo::exists(pluginPath),
        "NEBULA_MARKDOWN_PLUGIN_PATH does not point to the plugin");

    const QByteArray previousDirectory =
        qgetenv("NEBULA_MARKDOWN_PLUGIN_DIR");
    qputenv("NEBULA_MARKDOWN_PLUGIN_DIR",
            QFileInfo(pluginPath).absolutePath().toUtf8());
    qunsetenv("NEBULA_DISABLE_MARKDOWN_PLUGINS");

    {
        MarkdownRuntime runtime(QCoreApplication::applicationDirPath());
        QVERIFY(runtime.usesPlugin());
        QCOMPARE(runtime.activeRendererId(), QStringLiteral("md4c-html"));
        const QString html =
            MarkdownRenderer::toHtml(QStringLiteral("# 插件标题"));
        QVERIFY(html.contains(
            QStringLiteral("nebula-markdown-plugin:md4c")));
        QVERIFY(html.contains(QStringLiteral("<h1>")));
    }

    // Runtime 析构后必须解除钩子，后续调用回到内置 md4c。
    QVERIFY(!MarkdownRenderer::toHtml(QStringLiteral("# 内置标题"))
        .contains(QStringLiteral("nebula-markdown-plugin:md4c")));
    if (previousDirectory.isEmpty()) {
        qunsetenv("NEBULA_MARKDOWN_PLUGIN_DIR");
    } else {
        qputenv("NEBULA_MARKDOWN_PLUGIN_DIR", previousDirectory);
    }
}

void PluginManagerTest::processToolPluginCompletesIsolatedInvocation()
{
    const QString manifestPath =
        qEnvironmentVariable("NEBULA_TOOL_MANIFEST_PATH");
    QVERIFY2(!manifestPath.isEmpty() && QFileInfo::exists(manifestPath),
        "NEBULA_TOOL_MANIFEST_PATH does not point to tool.json");

    ProcessToolRuntime runtime;
    QString error;
    QVERIFY2(runtime.scan(QFileInfo(manifestPath).absolutePath(), &error),
             qPrintable(error));
    QCOMPARE(runtime.availableTools().size(), 1);
    QCOMPARE(runtime.availableTools().first().id, QStringLiteral("echo"));

    bool finished = false;
    Nebula::Plugin::ToolInvocationResult captured;
    connect(&runtime, &ProcessToolRuntime::invocationFinished, &runtime,
        [&finished, &captured](
            const QString&, const QString&,
            const Nebula::Plugin::ToolInvocationResult& result) {
            captured = result;
            finished = true;
        });
    const QString requestId = runtime.invoke(
        QStringLiteral("echo"),
        {{QStringLiteral("message"), QStringLiteral("hello")}},
        3000, &error);
    QVERIFY2(!requestId.isEmpty(), qPrintable(error));
    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QVERIFY2(captured.success, qPrintable(captured.error));
    QCOMPARE(captured.data.value(QStringLiteral("tool")).toString(),
             QStringLiteral("echo"));
    QCOMPARE(captured.data.value(QStringLiteral("arguments"))
                 .toObject().value(QStringLiteral("message")).toString(),
             QStringLiteral("hello"));
}

QTEST_GUILESS_MAIN(PluginManagerTest)

#include "tst_pluginmanager.moc"

