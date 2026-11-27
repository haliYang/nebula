#include "nebula/plugin/PluginManager.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QLibrary>
#include <QPluginLoader>

#include <algorithm>

namespace Nebula::Plugin {

PluginManager::PluginManager(QObject* parent)
    : QObject(parent)
{
}

PluginManager::~PluginManager()
{
    // Qt plugins can own QNetworkAccessManager instances and queued QObject
    // events that outlive the host manager during application teardown.
    // Keep the loader and plugin resident until process exit, which is also
    // what QLibrary::PreventUnloadHint requests.
    for (QPluginLoader* loader : m_loaders) {
        if (loader) {
            loader->setParent(nullptr);
        }
    }
}

bool PluginManager::scanProviders(const QString& directory, QString* error)
{
    if (!m_loaders.isEmpty()) {
        if (error) {
            *error = QStringLiteral(
                "PluginManager 已完成扫描；请创建新实例以切换插件目录");
        }
        return false;
    }
    QDir pluginDir(directory);
    if (!pluginDir.exists()) {
        if (error) {
            *error = QStringLiteral("插件目录不存在：%1").arg(directory);
        }
        return false;
    }

    m_providers.clear();
    const QFileInfoList candidates = pluginDir.entryInfoList(
        QDir::Files | QDir::Readable, QDir::Name);
    for (const QFileInfo& candidate : candidates) {
        if (!QLibrary::isLibrary(candidate.absoluteFilePath())) {
            continue;
        }
        // QPluginLoader itself performs strict suffix checks. Constructing the
        // loader first lets Qt reject unrelated runtime DLLs without resolving
        // their symbols.
        auto* loader = new QPluginLoader(candidate.absoluteFilePath(), this);
        // QObject trees and QtNetwork sockets inside a provider may still be
        // unwinding when the manager is destroyed. Keep trusted plugins resident
        // until process exit instead of risking an unload during callback teardown.
        loader->setLoadHints(QLibrary::PreventUnloadHint);
        const QJsonObject root = loader->metaData();
        const QJsonObject metadata =
            root.value(QStringLiteral("MetaData")).toObject();
        const int apiVersion =
            metadata.value(QStringLiteral("apiVersion")).toInt(-1);
        const QString id = metadata.value(QStringLiteral("id")).toString();
        if (root.isEmpty() || id.isEmpty()
            || apiVersion != kProviderApiVersion) {
            delete loader;
            continue;
        }
        if (std::any_of(
                m_providers.cbegin(), m_providers.cend(),
                [&id](const ProviderPluginInfo& info) {
                    return info.id == id;
                })) {
            delete loader;
            continue;
        }

        ProviderPluginInfo info;
        info.id = id;
        info.name = metadata.value(QStringLiteral("name")).toString(id);
        info.description =
            metadata.value(QStringLiteral("description")).toString();
        const QJsonArray models =
            metadata.value(QStringLiteral("models")).toArray();
        for (const QJsonValue& model : models) {
            const QString value = model.toString().trimmed();
            if (!value.isEmpty()) {
                info.suggestedModels.append(value);
            }
        }
        info.filePath = candidate.absoluteFilePath();
        info.apiVersion = apiVersion;
        info.loaded = loader->isLoaded();
        m_providers.append(info);
        m_loaders.insert(id, loader);
    }

    if (m_providers.isEmpty() && error) {
        *error = QStringLiteral("目录中没有兼容的 Provider 插件：%1")
                     .arg(directory);
    }
    return !m_providers.isEmpty();
}

QVector<ProviderPluginInfo> PluginManager::availableProviders() const
{
    QVector<ProviderPluginInfo> result = m_providers;
    for (ProviderPluginInfo& info : result) {
        if (QPluginLoader* loader = m_loaders.value(info.id)) {
            info.loaded = loader->isLoaded();
        }
    }
    return result;
}

IChatProviderPlugin* PluginManager::loadProvider(
    const QString& id, QString* error)
{
    QPluginLoader* loader = m_loaders.value(id);
    if (!loader) {
        if (error) {
            *error = QStringLiteral("未发现 Provider 插件：%1").arg(id);
        }
        return nullptr;
    }
    if (!loader->isLoaded() && !loader->load()) {
        if (error) {
            *error = QStringLiteral("加载 Provider 插件失败：%1")
                         .arg(loader->errorString());
        }
        return nullptr;
    }

    QObject* instance = loader->instance();
    auto* provider =
        qobject_cast<IChatProviderPlugin*>(instance);
    if (!provider && error) {
        *error = QStringLiteral("插件未实现 IChatProviderPlugin：%1").arg(id);
    }
    return provider;
}

bool PluginManager::isLoaded(const QString& id) const
{
    QPluginLoader* loader = m_loaders.value(id);
    return loader && loader->isLoaded();
}

} // namespace Nebula::Plugin

