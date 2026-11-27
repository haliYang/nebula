#pragma once

#include "nebula/plugin/MarkdownRendererPlugin.h"

#include <QObject>
#include <QtPlugin>

/**
 * @brief md4c Markdown 渲染器动态插件。
 *
 * 该插件只生成安全 HTML，不依赖 Widgets、QML 或 WebEngine，因此同一份
 * Markdown 结果可以被所有现有显示层消费。
 */
class Md4cMarkdownRendererPlugin final
    : public QObject
    , public Nebula::Plugin::IMarkdownRendererPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(
        IID "org.nebula.chat.markdown-renderer/1.0"
        FILE "plugin.json")
    Q_INTERFACES(Nebula::Plugin::IMarkdownRendererPlugin)

public:
    explicit Md4cMarkdownRendererPlugin(QObject* parent = nullptr);

    Nebula::Plugin::MarkdownRendererDescriptor descriptor() const override;
    QString renderHtml(const QString& markdown) const override;
};
