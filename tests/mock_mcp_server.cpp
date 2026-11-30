#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <iostream>
#include <string>

namespace {
void writeMessage(const QJsonObject& object)
{
    std::cout
        << QJsonDocument(object)
               .toJson(QJsonDocument::Compact)
               .constData()
        << '\n'
        << std::flush;
}

QJsonObject resultMessage(
    const QJsonValue& id,
    const QJsonObject& result)
{
    QJsonObject response;
    response.insert(
        QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    response.insert(QStringLiteral("id"), id);
    response.insert(QStringLiteral("result"), result);
    return response;
}
} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty()) {
            continue;
        }
        const QJsonDocument document =
            QJsonDocument::fromJson(
                QByteArray::fromStdString(line));
        if (!document.isObject()) {
            continue;
        }
        const QJsonObject request = document.object();
        const QString method =
            request.value(QStringLiteral("method")).toString();
        const QJsonValue id = request.value(QStringLiteral("id"));
        if (method == QStringLiteral("initialize")) {
            QJsonObject serverInfo;
            serverInfo.insert(
                QStringLiteral("name"), QStringLiteral("Mock MCP"));
            serverInfo.insert(
                QStringLiteral("version"), QStringLiteral("1.0.0"));
            QJsonObject capabilities;
            capabilities.insert(
                QStringLiteral("tools"), QJsonObject());
            QJsonObject result;
            result.insert(
                QStringLiteral("protocolVersion"),
                request.value(QStringLiteral("params"))
                    .toObject()
                    .value(QStringLiteral("protocolVersion")));
            result.insert(
                QStringLiteral("capabilities"), capabilities);
            result.insert(
                QStringLiteral("serverInfo"), serverInfo);
            writeMessage(resultMessage(id, result));
        } else if (method == QStringLiteral("tools/list")) {
            QJsonObject tool;
            tool.insert(
                QStringLiteral("name"), QStringLiteral("echo"));
            tool.insert(
                QStringLiteral("title"), QStringLiteral("Echo"));
            tool.insert(
                QStringLiteral("description"),
                QStringLiteral("Returns the supplied arguments."));
            QJsonObject schema;
            schema.insert(
                QStringLiteral("type"), QStringLiteral("object"));
            tool.insert(
                QStringLiteral("inputSchema"), schema);
            QJsonObject annotations;
            annotations.insert(
                QStringLiteral("readOnlyHint"), true);
            tool.insert(
                QStringLiteral("annotations"), annotations);
            QJsonArray tools;
            tools.append(tool);
            QJsonObject result;
            result.insert(QStringLiteral("tools"), tools);
            writeMessage(resultMessage(id, result));
        } else if (method == QStringLiteral("tools/call")) {
            const QJsonObject params =
                request.value(QStringLiteral("params")).toObject();
            QJsonObject content;
            content.insert(
                QStringLiteral("type"), QStringLiteral("text"));
            content.insert(
                QStringLiteral("text"),
                QString::fromUtf8(
                    QJsonDocument(
                        params.value(QStringLiteral("arguments"))
                            .toObject())
                        .toJson(QJsonDocument::Compact)));
            QJsonArray contents;
            contents.append(content);
            QJsonObject result;
            result.insert(
                QStringLiteral("content"), contents);
            result.insert(
                QStringLiteral("isError"), false);
            writeMessage(resultMessage(id, result));
        }
    }
    return 0;
}
