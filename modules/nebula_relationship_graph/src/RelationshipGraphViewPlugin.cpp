#include "nebula/relationship_graph/RelationshipGraphViewPlugin.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QLibrary>
#include <QPluginLoader>

namespace Nebula::RelationshipGraph {

ViewPluginLoader::ViewPluginLoader() = default;

ViewPluginLoader::~ViewPluginLoader()
{
    delete m_loader;
}

ViewWidget* ViewPluginLoader::createView(QWidget* parent)
{
    if (m_plugin) {
        return m_plugin->createView(parent);
    }
    if (m_pluginUnavailable) {
        return nullptr;
    }
    if (m_discoveryAttempted) {
        return nullptr;
    }
    m_discoveryAttempted = true;
    if (qEnvironmentVariableIsSet(
            "NEBULA_DISABLE_RELATIONSHIP_GRAPH_PLUGINS")) {
        m_pluginUnavailable = true;
        m_error = QStringLiteral("Relationship graph plugins are disabled.");
        return nullptr;
    }

    QStringList directories;
    const QString directPluginPath =
        qEnvironmentVariable(
            "NEBULA_RELATIONSHIP_GRAPH_VIEW_PLUGIN_PATH").trimmed();
    if (!directPluginPath.isEmpty()) {
        const QFileInfo pluginInfo(directPluginPath);
        if (pluginInfo.isFile()) {
            directories.append(pluginInfo.absolutePath());
        }
    }
    const QString overrideDirectory =
        qEnvironmentVariable(
            "NEBULA_RELATIONSHIP_GRAPH_PLUGIN_DIR").trimmed();
    if (!overrideDirectory.isEmpty()) {
        directories.append(overrideDirectory);
    }
    const QString applicationDirectory =
        QCoreApplication::applicationDirPath();
    directories
        << QDir(applicationDirectory).filePath(
               QStringLiteral("plugins/relationship_graph"))
        << QDir(applicationDirectory).filePath(
               QStringLiteral("../plugins/relationship_graph"));

    QStringList loadErrors;
    for (const QString& directoryPath : directories) {
        const QDir directory(directoryPath);
        if (!directory.exists()) {
            continue;
        }
        const QFileInfoList candidates = directory.entryInfoList(
            QDir::Files | QDir::Readable, QDir::Name);
        for (const QFileInfo& candidate : candidates) {
            if (!QLibrary::isLibrary(candidate.absoluteFilePath())) {
                continue;
            }
            auto* loader = new QPluginLoader(candidate.absoluteFilePath());
            const QJsonObject root = loader->metaData();
            const QJsonObject metadata =
                root.value(QStringLiteral("MetaData")).toObject();
            if (root.isEmpty()
                || metadata.value(
                    QStringLiteral("apiVersion")).toInt() != 1
                || !loader->load()) {
                loadErrors.append(loader->errorString());
                delete loader;
                continue;
            }
            auto* plugin = qobject_cast<IViewPlugin*>(
                loader->instance());
            if (!plugin) {
                loadErrors.append(
                    QStringLiteral("Plugin does not implement the graph view API."));
                delete loader;
                continue;
            }
            m_loader = loader;
            m_plugin = plugin;
            return plugin->createView(parent);
        }
    }

    m_pluginUnavailable = true;
    m_error = loadErrors.isEmpty()
        ? QStringLiteral("No compatible relationship graph view plugin was found.")
        : loadErrors.join(QLatin1Char('\n'));
    return nullptr;
}

QString ViewPluginLoader::errorString() const
{
    return m_error;
}

} // namespace Nebula::RelationshipGraph
