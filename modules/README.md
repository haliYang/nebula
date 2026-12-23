# Nebula 可复用模块

这里的模块不依赖 Nebula 主窗口，也不要求调用方接管插件系统。可以按需通过
`add_subdirectory` 引入，也可以安装后使用 `find_package`。

## 模块与依赖

| CMake 目标 | Qt 依赖 | 第三方依赖 | 主要职责 |
| --- | --- | --- | --- |
| `Nebula::ChatCore` | Core、Network | 无 | 消息 DTO、SSE、Chat Completions 请求 |
| `Nebula::Conversation` | Core | 无 | 会话模型与原子 JSON 持久化 |
| `Nebula::MarkdownCore` | Core、Gui | 内置 md4c | 安全 GFM HTML、Qt Markdown 文档 |
| `Nebula::MarkdownRuntime` | Core | MarkdownCore、PluginApi | Markdown HTML 插件优先与内置回退 |
| `Nebula::DocxExport` | Core | 内置 Python worker、python-docx、pybind11 | 独立进程 Markdown 转 Word，返回结构化警告 |
| `Nebula::PluginApi` | Core | 无 | Provider 动态插件稳定接口和 DTO |
| `Nebula::PluginHost` | Core | 无 | 插件元数据发现和按需加载 |
| `Nebula::ToolHost` | Core | PluginApi | 进程隔离 Tool 插件发现、JSON-RPC 和超时 |
| `Nebula::ThemePack` | Core、Gui | 无 | ThemePack 清单、路径解析和纯数据主题定义 |
| `Nebula::ProviderRuntime` | Core、Network | PluginApi、PluginHost | 插件优先、内置 ChatClient 回退的统一请求入口 |

这些模块都不依赖 `Widgets`、`Quick`、`QuickWidgets` 或 `WebEngine`。

## 通过源码目录接入

```cmake
add_subdirectory(path/to/nebula/modules/nebula_chat_core)
add_subdirectory(path/to/nebula/modules/nebula_conversation)
add_subdirectory(path/to/nebula/modules/nebula_markdown_core)

target_link_libraries(MyApp PRIVATE
    Nebula::ChatCore
    Nebula::Conversation
    Nebula::MarkdownCore
)
```

`Conversation` 会在未找到 `Nebula::ChatCore` 时自动引入相邻的 ChatCore 目录。
Markdown 模块自己携带 md4c，不要求宿主项目另外构建第三方解析器。

## 通过安装包接入

```powershell
cmake --install build --config Release `
  --component NebulaSDK `
  --prefix C:/NebulaSDK
```

消费方 CMake：

```cmake
find_package(NebulaChatCore CONFIG REQUIRED)
find_package(NebulaConversation CONFIG REQUIRED)
find_package(NebulaMarkdownCore CONFIG REQUIRED)

target_link_libraries(MyApp PRIVATE
    Nebula::ChatCore
    Nebula::Conversation
    Nebula::MarkdownCore
)
```

消费项目仍需使用与模块兼容的 Qt 版本。若对方完全不用 Qt，应通过后续的
Headless Runtime 或本地服务接口复用，而不是直接链接这些 C++ 模块。
