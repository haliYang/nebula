#pragma once

#include <QString>
#include <QUrl>

#include <functional>

class QTextDocument;

/**
 * @brief Markdown 到安全 HTML 的转换入口。
 *
 * 解析工作由 vendored md4c v0.6.0 完成。这里集中配置 GFM 扩展和安全策略，
 * Qt 图形层只负责把返回的 HTML 交给 QTextDocument。
 */
namespace MarkdownRenderer {

/**
 * @brief 可选的 Markdown 渲染路径。
 *
 * Md4c 与 QtMarkdown 都使用 QGraphicsTextItem；WebEngine 使用同一份
 * md4c HTML，但交给完整浏览器排版。
 */
enum class Backend {
    Md4c,
    QtMarkdown,
    WebEngine,
    QmlNative
};

/**
 * @brief Markdown 图片处理策略。
 *
 * 默认 Strip 保持聊天场景的安全边界。编辑器等受信任的本地编辑界面可以显式
 * 选择 AllowLocalFiles（仅本地）或 AllowLocalFilesAndData（本地 + 安全
 * Base64 图片）；远程 URL 始终会被移除。
 */
enum class ImagePolicy {
    Strip,
    AllowLocalFiles,
    AllowLocalFilesAndData
};

struct RenderOptions {
    ImagePolicy imagePolicy = ImagePolicy::Strip;
    /// 用于解析 Markdown 中的相对图片路径。
    QUrl baseUrl;
    /// 将段落中的单个源码换行提升为硬换行，保持编辑器预览与源码一致。
    bool preserveLineBreaks = false;
};

using HtmlHook = std::function<QString(const QString&)>;

/**
 * @brief 安装可选的 HTML 渲染钩子。
 *
 * 动态 Markdown 渲染器插件通过该钩子接入现有所有 Qt/QML/WebEngine 显示层。
 * owner 仅用于安全解除钩子，避免多个运行时实例析构时误清除新钩子。
 */
void setHtmlHook(const void* owner, HtmlHook hook);
void clearHtmlHook(const void* owner);

/// 设置当前进程使用的渲染后端；设置切换后由主窗口重建消息场景。
void setActiveBackend(Backend backend);
Backend activeBackend();
/// 用于 QSettings 持久化的稳定标识。
QString backendId(Backend backend);
Backend backendFromId(const QString& id);

/**
 * @brief 将 Markdown 转换为可交给 QTextDocument::setHtml() 的 HTML 片段。
 *
 * 启用表格、删除线、任务列表和宽松自动链接；关闭原始 HTML block/span。
 * 默认移除 Markdown 图片节点，避免模型输出触发本地文件或远程资源加载。
 */
QString toHtml(const QString& markdown);

/**
 * @brief 使用显式图片策略转换 Markdown。
 *
 * AllowLocalFiles 会绕开动态 HTML 钩子并直接使用内置 md4c，因为现有插件
 * 接口不携带渲染选项。默认 Strip 路径仍会优先使用已安装插件。
 */
QString toHtml(const QString& markdown, const RenderOptions& options);

/// 绕过动态渲染钩子，直接使用内置 md4c 实现。
QString toHtmlBuiltin(const QString& markdown);
QString toHtmlBuiltin(const QString& markdown, const RenderOptions& options);

/**
 * @brief 使用 Qt 原生 Markdown 方言渲染到 QTextDocument。
 *
 * 这是应用最初的渲染方式，保留用于效果对比。Qt 不执行原始 HTML；
 * 默认仍会移除图片节点，也可以通过 RenderOptions 显式允许本地图片。
 */
void renderQtMarkdown(
    QTextDocument* document,
    const QString& markdown,
    const RenderOptions& options = RenderOptions());

} // namespace MarkdownRenderer


