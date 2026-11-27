# OpenAI-compatible Provider 插件

动态 Provider 插件示例，通过 `Nebula::PluginApi` 暴露能力，在内部复用
`Nebula::ChatCore`。

插件元数据 ID 为 `openai-compatible`，支持：

- OpenAI Chat Completions 流式和非流式响应。
- `content` 与 `reasoning_content` 增量。
- 主动取消、HTTP/网络错误和完成原因。
- DeepSeek、Ollama 及自定义兼容服务。

插件 API 版本为 `1`。当前 Provider 接口和宿主界面均未使用插件私有类。
