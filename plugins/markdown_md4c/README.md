# md4c Markdown 渲染器插件

动态 Markdown 渲染器示例。插件只实现 Markdown 到安全 HTML 的转换：

- API ID：`md4c-html`
- API 版本：`1`
- 不依赖 Widgets、QML、WebEngine
- 复用 `Nebula::MarkdownCore` 内置 md4c 实现

宿主通过 `Nebula::MarkdownRuntime` 按需加载，并由现有 Qt/QML/WebEngine
显示层消费相同的 HTML 结果。
