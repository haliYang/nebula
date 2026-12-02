#include "WebEngineSuiteLoader.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QLibrary>
#include <QPluginLoader>

namespace Nebula::WebEngineSuite {

Loader::Loader() = default;

Loader::~Loader()
{
    delete m_loader;
}

bool Loader::discover()
{
    if (m_plugin) {
        return true;
    }
    if (m_unavailable || m_discoveryAttempted) {
        return false;
    }
    m_discoveryAttempted = true;
    if (qEnvironmentVariableIsSet(
            "NEBULA_DISABLE_WEBENGINE_SUITE_PLUGIN")) {
        m_unavailable = true;
        m_error = QStringLiteral(
            "WebEngine suite plugin is disabled.");
        return false;
    }

    QStringList directories;
    const QString directPath = qEnvironmentVariable(
        "NEBULA_WEBENGINE_SUITE_PLUGIN_PATH").trimmed();
    if (!directPath.isEmpty()) {
        const QFileInfo info(directPath);
        if (info.isFile()) {
            directories.append(info.absolutePath());
        }
    }
    const QString overrideDirectory = qEnvironmentVariable(
        "NEBULA_WEBENGINE_SUITE_PLUGIN_DIR").trimmed();
    if (!overrideDirectory.isEmpty()) {
        directories.append(overrideDirectory);
    }
    const QString applicationDirectory =
        QCoreApplication::applicationDirPath();
    directories
        << QDir(applicationDirectory).filePath(
               QStringLiteral("plugins/webengine_suite"))
        << QDir(applicationDirectory).filePath(
               QStringLiteral("../plugins/webengine_suite"));

    QStringList errors;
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
                errors.append(loader->errorString());
                delete loader;
                continue;
            }
            auto* plugin = qobject_cast<IPlugin*>(loader->instance());
            if (!plugin) {
                errors.append(QStringLiteral(
                    "Plugin does not implement the WebEngine suite API."));
                delete loader;
                continue;
            }
            m_loader = loader;
            m_plugin = plugin;
            return true;
        }
    }

    m_unavailable = true;
    m_error = errors.isEmpty()
        ? QStringLiteral("No compatible WebEngine suite plugin was found.")
        : errors.join(QLatin1Char('\n'));
    return false;
}

IPlugin* Loader::plugin()
{
    return discover() ? m_plugin : nullptr;
}

PreviewBackend* Loader::createPreview(
    MarkdownRuntime* runtime,
    QWidget* parent,
    QObject* owner)
{
    IPlugin* instance = plugin();
    return instance
        ? instance->createPreview(runtime, parent, owner)
        : nullptr;
}

LiveEditorBackend* Loader::createLiveEditor(
    QWidget* parent, QObject* owner)
{
    IPlugin* instance = plugin();
    return instance
        ? instance->createLiveEditor(parent, owner)
        : nullptr;
}

ExportBackend* Loader::createExporter(
    MarkdownRuntime* runtime,
    QWidget* uiParent,
    QObject* owner)
{
    IPlugin* instance = plugin();
    return instance
        ? instance->createExporter(runtime, uiParent, owner)
        : nullptr;
}

QString Loader::errorString() const
{
    return m_error;
}

Loader& webEngineSuiteLoader()
{
    static Loader loader;
    return loader;
}

} // namespace Nebula::WebEngineSuite
