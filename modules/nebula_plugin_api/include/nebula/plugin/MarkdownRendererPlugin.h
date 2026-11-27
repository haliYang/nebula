#pragma once

#include <QString>
#include <QtPlugin>

/**
 * @brief Markdown 渲染器动态插件 ABI。
 *
 * 插件只负责把 Markdown 转换为安全 HTML，不创建 QWidget/QML 对象。
 * Widget、QML、WebEngine 等显示层由宿主决定，因此同一个解析插件可以
 * 被不同界面复用。
 */
namespace Nebula::Plugin {

inline constexpr int kMarkdownRendererApiVersion = 1;
inline constexpr const char* kMarkdownRendererPluginIid =
    "org.nebula.chat.markdown-renderer/1.0";

struct MarkdownRendererDescriptor {
    QString id;
    QString name;
    QString description;
};

class IMarkdownRendererPlugin
{
public:
    virtual ~IMarkdownRendererPlugin() = default;

    virtual MarkdownRendererDescriptor descriptor() const = 0;
    virtual QString renderHtml(const QString& markdown) const = 0;
};

} // namespace Nebula::Plugin

Q_DECLARE_INTERFACE(
    Nebula::Plugin::IMarkdownRendererPlugin,
    "org.nebula.chat.markdown-renderer/1.0")

