#include "nebula/tool/ProcessToolRuntime.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QProcess>
#include <QTimer>

#include <algorithm>

ProcessToolRuntime::ProcessToolRuntime(QObject* parent)
    : QObject(parent)
{
}

bool ProcessToolRuntime::scan(const QString& directory, QString* error)
{
    m_tools.clear();
    QDir root(directory);
    if (!root.exists()) {
        if (error) {
            *error = QStringLiteral("工具插件目录不存在：%1").arg(directory);
        }
        return false;
    }

    const QFileInfoList manifests = root.entryInfoList(
        {QStringLiteral("tool.json")},
        QDir::Files | QDir::Readable,
        QDir::Name);
    QFileInfoList candidates = manifests;
    const QFileInfoList subdirs = root.entryInfoList(
        QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo& subdir : subdirs) {
        QFileInfo manifest(QDir(subdir.absoluteFilePath()).filePath(
            QStringLiteral("tool.json")));
        if (manifest.exists()) {
            candidates.append(manifest);
        }
    }

    for (const QFileInfo& manifestInfo : candidates) {
        QFile file(manifestInfo.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        QJsonParseError parseError;
        const QJsonDocument document =
            QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError
            || !document.isObject()) {
            continue;
        }
        const QJsonObject object = document.object();
        if (object.value(QStringLiteral("apiVersion")).toInt(-1)
            != Nebula::Plugin::kToolPluginApiVersion) {
            continue;
        }
        Nebula::Plugin::ToolPluginDescriptor descriptor;
        descriptor.id = object.value(QStringLiteral("id")).toString().trimmed();
        descriptor.name =
            object.value(QStringLiteral("name")).toString().trimmed();
        descriptor.description =
            object.value(QStringLiteral("description")).toString();
        QString executable =
            object.value(QStringLiteral("executable")).toString();
        if (!executable.isEmpty()
            && !QFileInfo(executable).isAbsolute()) {
            executable = manifestInfo.absoluteDir().filePath(executable);
        }
        descriptor.executablePath = executable;
        for (const QJsonValue& permission :
             object.value(QStringLiteral("permissions")).toArray()) {
            descriptor.permissions.append(permission.toString());
        }
        if (descriptor.id.isEmpty() || descriptor.name.isEmpty()
            || !QFileInfo::exists(descriptor.executablePath)) {
            continue;
        }
        const bool duplicate = std::any_of(
            m_tools.cbegin(), m_tools.cend(),
            [&descriptor](const Nebula::Plugin::ToolPluginDescriptor& tool) {
                return tool.id == descriptor.id;
            });
        if (!duplicate) {
            m_tools.append(descriptor);
        }
    }

    if (m_tools.isEmpty() && error) {
        *error = QStringLiteral("未发现兼容的 Tool 插件：%1").arg(directory);
    }
    return !m_tools.isEmpty();
}

QVector<Nebula::Plugin::ToolPluginDescriptor>
ProcessToolRuntime::availableTools() const
{
    return m_tools;
}

const Nebula::Plugin::ToolPluginDescriptor* ProcessToolRuntime::findTool(
    const QString& id) const
{
    const auto it = std::find_if(
        m_tools.cbegin(), m_tools.cend(),
        [&id](const Nebula::Plugin::ToolPluginDescriptor& tool) {
            return tool.id == id;
        });
    return it == m_tools.cend() ? nullptr : &*it;
}

QString ProcessToolRuntime::invoke(
    const QString& toolId,
    const QJsonObject& arguments,
    int timeoutMs,
    QString* error)
{
    const Nebula::Plugin::ToolPluginDescriptor* tool = findTool(toolId);
    if (!tool) {
        if (error) {
            *error = QStringLiteral("未知 Tool 插件：%1").arg(toolId);
        }
        return QString();
    }

    const QString requestId =
        QStringLiteral("tool-%1").arg(m_nextRequest++);
    auto* process = new QProcess(this);
    auto* timeout = new QTimer(this);
    timeout->setSingleShot(true);
    RunningInvocation invocation;
    invocation.toolId = toolId;
    invocation.requestId = requestId;
    invocation.process = process;
    invocation.timeout = timeout;
    m_running.insert(requestId, invocation);

    connect(process, &QProcess::errorOccurred, this,
        [this, requestId](QProcess::ProcessError) {
            const RunningInvocation running = m_running.value(requestId);
            if (running.process) {
                Nebula::Plugin::ToolInvocationResult result;
                result.error = QStringLiteral("工具进程错误：%1")
                    .arg(running.process->errorString());
                finishInvocation(running, result);
            }
        });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(
                &QProcess::finished),
        this, [this, requestId](int exitCode, QProcess::ExitStatus status) {
            const RunningInvocation running = m_running.value(requestId);
            if (!running.process) {
                return;
            }
            Nebula::Plugin::ToolInvocationResult result;
            if (status != QProcess::NormalExit || exitCode != 0) {
                result.error = QStringLiteral("工具进程异常退出：%1")
                    .arg(exitCode);
                finishInvocation(running, result);
                return;
            }
            const QByteArray output = running.process->readAllStandardOutput();
            QJsonParseError parseError;
            const QJsonDocument response =
                QJsonDocument::fromJson(output, &parseError);
            if (parseError.error != QJsonParseError::NoError
                || !response.isObject()) {
                result.error = QStringLiteral("工具返回了无效 JSON：%1")
                    .arg(parseError.errorString());
                finishInvocation(running, result);
                return;
            }
            const QJsonObject object = response.object();
            if (object.value(QStringLiteral("id")).toString() != requestId) {
                result.error = QStringLiteral("工具响应 ID 不匹配");
                finishInvocation(running, result);
                return;
            }
            if (object.contains(QStringLiteral("error"))) {
                result.error = object.value(QStringLiteral("error"))
                    .toObject().value(QStringLiteral("message")).toString();
                finishInvocation(running, result);
                return;
            }
            result.success = true;
            result.data = object.value(QStringLiteral("result")).toObject();
            finishInvocation(running, result);
        });
    connect(timeout, &QTimer::timeout, this, [this, requestId]() {
        const RunningInvocation running = m_running.value(requestId);
        if (!running.process) {
            return;
        }
        Nebula::Plugin::ToolInvocationResult result;
        result.error = QStringLiteral("工具调用超时");
        running.process->kill();
        finishInvocation(running, result);
    });

    QJsonObject request;
    request.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    request.insert(QStringLiteral("id"), requestId);
    request.insert(QStringLiteral("method"), QStringLiteral("tools/call"));
    request.insert(QStringLiteral("params"), arguments);
    process->start(tool->executablePath);
    if (!process->waitForStarted(1500)) {
        if (error) {
            *error = QStringLiteral("无法启动工具进程：%1")
                         .arg(process->errorString());
        }
        finishInvocation(invocation, Nebula::Plugin::ToolInvocationResult{
            false, QJsonObject(), process->errorString()});
        return requestId;
    }
    process->write(QJsonDocument(request).toJson(QJsonDocument::Compact));
    process->write("\n");
    process->closeWriteChannel();
    timeout->start(timeoutMs);
    return requestId;
}

void ProcessToolRuntime::finishInvocation(
    RunningInvocation invocation,
    const Nebula::Plugin::ToolInvocationResult& result)
{
    if (!m_running.contains(invocation.requestId)) {
        return;
    }
    m_running.remove(invocation.requestId);
    if (invocation.timeout) {
        invocation.timeout->stop();
        invocation.timeout->deleteLater();
    }
    if (invocation.process) {
        invocation.process->disconnect(this);
        invocation.process->deleteLater();
    }
    emit invocationFinished(
        invocation.toolId, invocation.requestId, result);
    if (m_running.isEmpty() && !invocation.process) {
        return;
    }
}

