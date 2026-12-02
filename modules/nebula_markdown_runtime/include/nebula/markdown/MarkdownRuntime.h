#pragma once

#include "nebula/markdown/MarkdownRenderer.h"
#include "nebula/plugin/MarkdownRendererPlugin.h"

#include <QMutex>
#include <QObject>
#include <QString>

class QPluginLoader;

/**
 * @brief Markdown HTML 插件运行时。
 *
 * 首次使用 HTML 渲染时发现并加载兼容的 Markdown 渲染插件，并把插件接入
 * MarkdownCore 的 HTML 钩子。插件缺失时继续使用内置 md4c。显示层只调用现有
 * MarkdownRenderer::toHtml，不需要知道插件是否存在。
 */
class MarkdownRuntime final : public QObject
{
    Q_OBJECT

public:
    explicit MarkdownRuntime(
        const QString& applicationDirectory = QString(),
        QObject* parent = nullptr);
    ~MarkdownRuntime() override;

    bool usesPlugin() const;
    QString activeRendererId() const;
    QString activeBackendName() const;
    QString renderHtml(const QString& markdown) const;
    QString renderHtml(
        const QString& markdown,
        const MarkdownRenderer::RenderOptions& options) const;

private:
    void ensurePluginDiscovered() const;
    void discoverPlugin(const QString& applicationDirectory) const;

    QString m_applicationDirectory;
    mutable QPluginLoader* m_loader = nullptr;
    mutable Nebula::Plugin::IMarkdownRendererPlugin* m_plugin = nullptr;
    mutable QString m_activeRendererId;
    mutable bool m_pluginDiscoveryAttempted = false;
    mutable QMutex m_pluginDiscoveryMutex;
};

