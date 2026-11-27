#pragma once

#include "nebula/plugin/ToolPlugin.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QVector>

class QProcess;
class QTimer;

/**
 * @brief 进程隔离工具插件运行时。
 *
 * 每次调用启动独立工具进程，通过 stdin/stdout 交换单行 JSON-RPC。
 * 工具崩溃、死循环或权限问题不会直接破坏宿主进程。
 */
class ProcessToolRuntime : public QObject
{
    Q_OBJECT

public:
    explicit ProcessToolRuntime(QObject* parent = nullptr);

    bool scan(const QString& directory, QString* error = nullptr);
    QVector<Nebula::Plugin::ToolPluginDescriptor> availableTools() const;

    /// 返回宿主生成的 requestId；完成时发出 invocationFinished。
    QString invoke(const QString& toolId,
                   const QJsonObject& arguments,
                   int timeoutMs = 10000,
                   QString* error = nullptr);

signals:
    void invocationFinished(
        const QString& toolId,
        const QString& requestId,
        const Nebula::Plugin::ToolInvocationResult& result);

private:
    struct RunningInvocation {
        QString toolId;
        QString requestId;
        QProcess* process = nullptr;
        QTimer* timeout = nullptr;
    };

    void finishInvocation(
        RunningInvocation invocation,
        const Nebula::Plugin::ToolInvocationResult& result);
    const Nebula::Plugin::ToolPluginDescriptor* findTool(
        const QString& id) const;

    QVector<Nebula::Plugin::ToolPluginDescriptor> m_tools;
    QHash<QString, RunningInvocation> m_running;
    quint64 m_nextRequest = 1;
};

