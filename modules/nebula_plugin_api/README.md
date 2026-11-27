# Nebula::PluginApi

应用和动态插件共享的稳定接口包。它只依赖 Qt Core，不包含网络实现、界面或
插件加载器。

当前定义 `IChatProviderPlugin`：

- 插件通过纯虚接口提供 Provider 描述。
- 宿主通过 `IChatProviderHost` 接收流式正文、思考过程、完成和错误。
- 请求与回调只使用 Qt 基础类型，不暴露 Nebula 内部类。
- `kProviderApiVersion` 用于拒绝不兼容的二进制插件。
