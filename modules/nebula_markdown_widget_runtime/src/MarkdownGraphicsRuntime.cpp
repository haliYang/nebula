#include "nebula/markdown/MarkdownGraphicsRuntime.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QLibrary>
#include <QPluginLoader>
namespace {
QObject* loadPlugin()
{
    const QStringList candidates = {
        qEnvironmentVariable("NEBULA_WEBENGINE_PLUGIN_DIR"),
        QDir(QCoreApplication::applicationDirPath()).filePath("plugins/renderers/markdown/webengine"),
        QDir(QCoreApplication::applicationDirPath()).filePath("../plugins/renderers/markdown/webengine")
    };
    for (const QString& basePath : candidates) {
        if (basePath.isEmpty()) continue;
        QDir base(basePath);
        QStringList dirs = {basePath};
        for (const QString& child : base.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            dirs.append(base.filePath(child));
        for (const QString& path : dirs) {
            const QFileInfoList files = QDir(path).entryInfoList(QDir::Files);
            for (const QFileInfo& file : files) {
                if (!QLibrary::isLibrary(file.absoluteFilePath())) continue;
                auto* loader = new QPluginLoader(file.absoluteFilePath());
                loader->setLoadHints(QLibrary::PreventUnloadHint);
                const auto meta = loader->metaData().value("MetaData").toObject();
                if (meta.value("apiVersion").toInt(-1) != Nebula::Plugin::kMarkdownWidgetApiVersion
                    || !loader->load()) { delete loader; continue; }
                return loader->instance();
            }
        }
    }
    return nullptr;
}
}
MarkdownGraphicsRuntime::MarkdownGraphicsRuntime(QObject* parent) : QObject(parent)
{
    m_pluginObject = loadPlugin();
    m_plugin = qobject_cast<Nebula::Plugin::IMarkdownGraphicsViewPlugin*>(m_pluginObject);
}
MarkdownGraphicsRuntime* MarkdownGraphicsRuntime::instance()
{
    static auto* runtime = new MarkdownGraphicsRuntime(qApp);
    return runtime;
}
bool MarkdownGraphicsRuntime::usesPlugin() const { return m_plugin != nullptr; }
Nebula::Plugin::IMarkdownGraphicsView* MarkdownGraphicsRuntime::createView(
    QGraphicsItem* parent, Nebula::Plugin::IMarkdownGraphicsViewHost* host)
{ return m_plugin ? m_plugin->createView(parent, host) : nullptr; }
void MarkdownGraphicsRuntime::destroyView(Nebula::Plugin::IMarkdownGraphicsView* view)
{ if (m_plugin && view) m_plugin->destroyView(view); }

