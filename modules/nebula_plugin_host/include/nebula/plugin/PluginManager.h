#pragma once

#include "nebula/plugin/ProviderPlugin.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>

class QPluginLoader;

namespace Nebula::Plugin {

struct ProviderPluginInfo {
    QString id;
    QString name;
    QString description;
    QStringList suggestedModels;
    QString filePath;
    int apiVersion = 0;
    bool loaded = false;
};

/**
 * @brief Provider 动态插件发现和按需加载器。
 *
 * 扫描阶段只读取 QPluginLoader 元数据，不实例化插件。真正选择某个
 * Provider 后才加载 DLL/SO。活跃插件不在进程内卸载，避免正在执行的网络
 * 请求和回调落入已释放代码。
 */
class PluginManager : public QObject
{
    Q_OBJECT

public:
    explicit PluginManager(QObject* parent = nullptr);
    ~PluginManager() override;

    /// 扫描目录中的动态库；无效或 API 版本不兼容的插件会被跳过。
    bool scanProviders(const QString& directory, QString* error = nullptr);
    QVector<ProviderPluginInfo> availableProviders() const;

    /// 首次调用时加载动态库，后续调用复用同一个插件实例。
    IChatProviderPlugin* loadProvider(
        const QString& id, QString* error = nullptr);
    bool isLoaded(const QString& id) const;

private:
    QVector<ProviderPluginInfo> m_providers;
    QHash<QString, QPluginLoader*> m_loaders;
};

} // namespace Nebula::Plugin

