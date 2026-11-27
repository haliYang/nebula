#include "nebula/markdown/MarkdownRuntime.h"

#include "nebula/markdown/MarkdownRenderer.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QLibrary>
#include <QPluginLoader>

#include <algorithm>

MarkdownRuntime::MarkdownRuntime(
    const QString& applicationDirectory, QObject* parent)
    : QObject(parent)
{
    discoverPlugin(applicationDirectory);
    MarkdownRenderer::setHtmlHook(this, [this](const QString& markdown) {
        return renderHtml(markdown);
    });
}

MarkdownRuntime::~MarkdownRuntime()
{
    MarkdownRenderer::clearHtmlHook(this);
    if (m_loader) {
        // The rendering plugin is process-lifetime, matching ProviderRuntime.
        m_loader->setParent(nullptr);
    }
}

void MarkdownRuntime::discoverPlugin(const QString& applicationDirectory)
{
    if (qEnvironmentVariableIsSet("NEBULA_DISABLE_MARKDOWN_PLUGINS")) {
        return;
    }

    QStringList candidates;
    const QString overrideDirectory =
        qEnvironmentVariable("NEBULA_MARKDOWN_PLUGIN_DIR").trimmed();
    if (!overrideDirectory.isEmpty()) {
        candidates.append(overrideDirectory);
    }
    if (!applicationDirectory.isEmpty()) {
        candidates
            << QDir(applicationDirectory).filePath(
                   QStringLiteral("plugins/renderers/markdown/md4c"))
            << QDir(applicationDirectory).filePath(
                   QStringLiteral("../plugins/renderers/markdown/md4c"));
    }

    QStringList directories;
    for (const QString& candidate : candidates) {
        directories.append(candidate);
        const QDir base(candidate);
        if (!base.exists()) {
            continue;
        }
        const QStringList children = base.entryList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString& child : children) {
            directories.append(base.filePath(child));
        }
    }

    for (const QString& directory : directories) {
        QDir pluginDir(directory);
        if (!pluginDir.exists()) {
            continue;
        }
        const QFileInfoList files = pluginDir.entryInfoList(
            QDir::Files | QDir::Readable, QDir::Name);
        for (const QFileInfo& file : files) {
            if (!QLibrary::isLibrary(file.absoluteFilePath())) {
                continue;
            }
            auto* loader = new QPluginLoader(file.absoluteFilePath(), this);
            loader->setLoadHints(QLibrary::PreventUnloadHint);
            const QJsonObject root = loader->metaData();
            const QJsonObject metadata =
                root.value(QStringLiteral("MetaData")).toObject();
            const int apiVersion =
                metadata.value(QStringLiteral("apiVersion")).toInt(-1);
            const QString id =
                metadata.value(QStringLiteral("id")).toString();
            if (root.isEmpty() || id.isEmpty()
                || apiVersion
                    != Nebula::Plugin::kMarkdownRendererApiVersion
                || !loader->load()) {
                delete loader;
                continue;
            }
            auto* plugin = qobject_cast<
                Nebula::Plugin::IMarkdownRendererPlugin*>(
                    loader->instance());
            if (!plugin) {
                delete loader;
                continue;
            }
            m_loader = loader;
            m_plugin = plugin;
            m_activeRendererId = id;
            return;
        }
    }
}

bool MarkdownRuntime::usesPlugin() const
{
    return m_plugin != nullptr;
}

QString MarkdownRuntime::activeRendererId() const
{
    return m_activeRendererId;
}

QString MarkdownRuntime::activeBackendName() const
{
    return m_plugin
        ? QStringLiteral("动态 Markdown 插件") : QStringLiteral("内置 md4c");
}

QString MarkdownRuntime::renderHtml(const QString& markdown) const
{
    return m_plugin
        ? m_plugin->renderHtml(markdown)
        : MarkdownRenderer::toHtmlBuiltin(markdown);
}

QString MarkdownRuntime::renderHtml(
    const QString& markdown,
    const MarkdownRenderer::RenderOptions& options) const
{
    if (options.imagePolicy == MarkdownRenderer::ImagePolicy::Strip
        && m_plugin) {
        return m_plugin->renderHtml(markdown);
    }
    return MarkdownRenderer::toHtmlBuiltin(markdown, options);
}

