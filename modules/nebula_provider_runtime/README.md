# Nebula::ProviderRuntime

对 UI 暴露与 `ChatClient` 相同的请求 API 和信号：

- 优先发现并加载 `openai-compatible` 动态 Provider 插件。
- 插件不可用时回退到内置 `ChatClient`。
- `NEBULA_DISABLE_PROVIDER_PLUGINS` 可强制使用内置实现。
- `NEBULA_PROVIDER_PLUGIN_DIR` 可覆盖插件目录。

宿主界面不需要知道请求来自 DLL 还是内置实现，也不会接触插件私有类。
带 `tools` 的请求使用内置 `ChatClient`，以保持工具调用协议兼容；普通请求
仍优先使用 Provider 插件。
