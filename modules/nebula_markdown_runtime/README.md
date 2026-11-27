# Nebula::MarkdownRuntime

负责发现动态 Markdown HTML 渲染插件，并把插件接入现有显示层：

- 优先使用兼容的 `IMarkdownRendererPlugin`。
- 插件缺失或加载失败时使用内置 md4c。
- 通过 MarkdownCore 的 HTML 钩子接入 Qt、QML 和 WebEngine 路径。
- 显示层不需要创建插件对象，也不需要直接依赖 PluginHost。

调试环境变量：

```text
NEBULA_DISABLE_MARKDOWN_PLUGINS=1
NEBULA_MARKDOWN_PLUGIN_DIR=<自定义插件目录>
```
