#include "AiTranscriptBuilder.h"

#include <nebula/conversation/Conversation.h>

#include <QCoreApplication>

namespace {
QString translate(const char* text)
{
    return QCoreApplication::translate("MarkdownEditorWindow", text);
}
} // namespace

QString AiTranscriptBuilder::build(const Conversation& conversation)
{
    QString transcript = QStringLiteral("# NEBULA\n\n");
    if (conversation.messages.isEmpty()) {
        transcript += translate("在下方输入内容开始一段新的对话。\n");
        return transcript;
    }
    for (const ChatMessage& message : conversation.messages) {
        if (message.role == ChatRole::System) {
            continue;
        }
        transcript += message.role == ChatRole::User
            ? translate("## 你\n\n")
            : (message.role == ChatRole::Tool
                   ? translate("## MCP 工具结果\n\n")
                   : translate("## NEBULA\n\n"));
        if (message.role == ChatRole::Tool) {
            transcript += QStringLiteral("```json\n%1\n```")
                              .arg(message.content.trimmed());
        } else if (message.content.trimmed().isEmpty()) {
            transcript += message.role == ChatRole::Assistant
                ? (message.toolCalls.isEmpty()
                       ? translate("_正在生成…_")
                       : translate("_正在请求 MCP 工具…_"))
                : QString();
        } else {
            transcript += message.content;
        }
        if (!message.reasoning.trimmed().isEmpty()) {
            QString reasoning = message.reasoning;
            reasoning.replace(QLatin1Char('\n'), QStringLiteral("\n> "));
            transcript += translate("\n\n> **思考过程**\n>\n> ")
                + reasoning;
        }
        transcript += QStringLiteral("\n\n---\n\n");
    }
    return transcript;
}
