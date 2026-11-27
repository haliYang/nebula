#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

/**
 * 最小进程隔离工具插件：读取一行 JSON-RPC，返回一行 JSON。
 * 真正的工具应继续拆分参数校验、权限检查和资源边界控制。
 */
int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTextStream input(stdin);
    input.setCodec("UTF-8");
    const QString line = input.readLine();

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(line.toUtf8(), &parseError);
    QJsonObject response;
    response.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        QJsonObject error;
        error.insert(QStringLiteral("code"), -32700);
        error.insert(QStringLiteral("message"), QStringLiteral("invalid JSON"));
        response.insert(QStringLiteral("error"), error);
    } else {
        const QJsonObject request = document.object();
        response.insert(QStringLiteral("id"),
                        request.value(QStringLiteral("id")));
        QJsonObject result;
        result.insert(QStringLiteral("tool"), QStringLiteral("echo"));
        result.insert(QStringLiteral("arguments"),
                      request.value(QStringLiteral("params")).toObject());
        response.insert(QStringLiteral("result"), result);
    }

    QTextStream output(stdout);
    output.setCodec("UTF-8");
    output << QString::fromUtf8(
        QJsonDocument(response).toJson(QJsonDocument::Compact))
        << '\n';
    output.flush();
    return 0;
}
