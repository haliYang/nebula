#include <nebula/chat/ChatTypes.h>
#include <nebula/conversation/Conversation.h>
#include <nebula/markdown/MarkdownRenderer.h>
#include <nebula/markdown/MarkdownRuntime.h>
#include <nebula/provider/ProviderRuntime.h>

#include <QCoreApplication>
#include <QJsonDocument>
#include <QTextStream>

/**
 * 最小复用示例：消费方只链接三个模块即可使用消息、会话和 Markdown 能力，
 * 不需要引入 MainWindow、主题管理器、插件管理器或任何 Qt UI 模块。
 */
int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);

    Conversation conversation =
        Conversation::create(QStringLiteral("custom"),
                             QStringLiteral("example-model"));

    ChatMessage message;
    message.role = ChatRole::Assistant;
    message.content = QStringLiteral(
        "## 模块复用\n\n"
        "Nebula 的 **MarkdownCore** 可以独立嵌入其他 Qt 项目。");
    conversation.messages.append(message);
    conversation.updateTitleFromFirstMessage();

    QTextStream output(stdout);
    output.setCodec("UTF-8");
    ProviderRuntime providerRuntime(QCoreApplication::applicationDirPath());
    MarkdownRuntime markdownRuntime(QCoreApplication::applicationDirPath());
    output << QStringLiteral("Provider backend: %1\n")
        .arg(providerRuntime.activeBackendName());
    output << QStringLiteral("Markdown backend: %1\n")
        .arg(markdownRuntime.activeBackendName());
    output << MarkdownRenderer::toHtml(message.content) << '\n';
    output << QString::fromUtf8(
        QJsonDocument(conversation.toJson()).toJson(QJsonDocument::Compact))
        << '\n';
    return 0;
}
