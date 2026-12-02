# 可复用模块架构

项目采用“模块优先、插件后置”的结构。跨项目复用依靠低依赖 CMake 模块，
桌面程序只是这些模块的一个组合宿主。

## 当前模块边界

```text
Nebula::MarkdownCore      Qt Core + Qt Gui + vendored md4c
Nebula::MarkdownRuntime   MarkdownCore + renderer plugin
Nebula::ChatCore          Qt Core + Qt Network
Nebula::Icons             Qt Core + Gui，Fluent 图标字体与目录
Nebula::Conversation      Qt Core + Nebula::ChatCore
Nebula::PluginApi         Qt Core，Provider 插件接口
Nebula::PluginHost        Qt Core + PluginApi，插件发现与按需加载
Nebula::ToolHost          Qt Core，进程隔离工具插件运行时
Nebula::ThemePack         Qt Core + Gui，ThemePack 清单与主题纯数据
Nebula::ProviderRuntime   ChatCore + PluginHost，插件优先的统一请求入口

Nebula Desktop
├── Widgets / QGraphicsView
├── QML / QuickWidgets
├── WebEngine（当前仍为内置可选后端）
└── AppSettings / 主题 / 插件宿主
```

`ChatCore`、`Icons`、`Conversation`、`MarkdownCore`、`MarkdownRuntime`、
`PluginApi`、`PluginHost` 和 `ProviderRuntime` 均不依赖 `Widgets`、`Quick`、
`WebEngine` 或 Nebula 主窗口。调用方不需要启动完整 Nebula。

## 两种接入方式

### 源码目录

```cmake
add_subdirectory(path/to/modules/nebula_chat_core)
add_subdirectory(path/to/modules/nebula_icons)
add_subdirectory(path/to/modules/nebula_conversation)
add_subdirectory(path/to/modules/nebula_markdown_core)

target_link_libraries(MyApp PRIVATE
    Nebula::ChatCore
    Nebula::Icons
    Nebula::Conversation
    Nebula::MarkdownCore
)
```

### 安装后 find_package

```powershell
cmake --install build --config Release `
  --component NebulaSDK `
  --prefix C:/NebulaSDK
```

```cmake
find_package(NebulaChatCore CONFIG REQUIRED)
find_package(NebulaIcons CONFIG REQUIRED)
find_package(NebulaConversation CONFIG REQUIRED)
find_package(NebulaMarkdownCore CONFIG REQUIRED)
```

安装内容包括公开头文件、静态库、CMake targets、版本文件和模块 README。

## 设计约束

可复用模块必须遵守以下规则：

1. 不引用 `MainWindow`、`SettingsDialog`、QML Controller 等应用类。
2. 不依赖应用级主题、QSettings 或插件管理器单例。
3. 公共头文件使用 `nebula/<module>/` 命名空间。
4. 第三方依赖随模块保存，或有明确的最小依赖声明。
5. 每个模块有独立 README、测试和最小消费示例。
6. 不使用 Qt WebEngine/Widgets 作为无界面模块的隐式依赖。

## 与插件系统的关系

模块是编译期可组合能力，插件是运行时选择机制：

```text
可复用模块
    ↓ 被桌面程序链接
Nebula Desktop
    ↓ 按需加载
Provider / Renderer / Tool / Exporter 插件
```

Provider 插件已经建立在 `Nebula::PluginApi` 上。其他项目不必启用
PluginManager，也不需要接受 Nebula 的动态插件 ABI；只有需要动态扩展时才
链接 `Nebula::PluginHost`。

当前动态插件为：

```text
plugins/provider_openai_compatible/
plugins/markdown_md4c/
plugins/relationship_graph_web/
plugins/webengine_suite/
plugins/tools/echo_tool/
plugins/themes/ember-noir/
```

`PluginManager` 先读取插件元数据，选择具体 Provider 后才加载 DLL/SO。
插件 API 版本写入元数据，不兼容版本会直接跳过。已加载插件保持到进程退出，
避免网络回调期间卸载动态库。

Widget 和 QML 前端现在都通过 `ProviderRuntime` 发送请求。运行时优先使用
`openai-compatible` 动态插件；插件目录不存在、加载失败或设置
`NEBULA_DISABLE_PROVIDER_PLUGINS` 时自动回退到内置 `ChatClient`。

Markdown 通过 `MarkdownRuntime` 加载 `md4c-html` 渲染插件。插件只输出安全
HTML，Qt/QML/WebEngine 显示层保持不变。设置
`NEBULA_DISABLE_MARKDOWN_PLUGINS` 可强制使用内置 md4c。

关系图谱的 Canvas 与神经网络 Web 视图通过 `relationship-graph-web` 插件按需
加载；原生 Qt 图谱和关系扫描仍由 `Nebula::RelationshipGraph` 提供。插件不
存在、加载失败或设置 `NEBULA_DISABLE_RELATIONSHIP_GRAPH_PLUGINS` 时自动回退
原生视图。Web 页面与视频位于插件资源目录，不嵌入主程序 EXE。

WebEngine Markdown 预览、Live Editor 和 HTML/PDF 导出统一由
`webengine-suite` 插件提供。主程序不再直接导入 QtWebEngine；插件在首次使用
相应功能时加载。插件缺失时预览回退 Qt，HTML 导出仍可用，PDF 和 Live Editor
会明确提示需要插件。设置 `NEBULA_DISABLE_WEBENGINE_SUITE_PLUGIN` 可禁用插件。

Markdown 编辑器宿主内部也按职责分层：主题解析、预览样式和 AI 会话文稿转换
是可独立测试的适配模块；预览与大纲同步、文档保存导出、知识库、设置、
关系图谱、AI 工作页以及窗口事件使用单独的窗口实现单元。`DocumentWorkspace` 统一提供
标签页类型、ID 和文本文档索引，`DocumentDropTarget` 统一过滤拖入的本地文档，
避免界面层重复实现相同规则。

应用提供 `NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW=ON` 构建档位。该档位不链接
QtWebEngine、QML、Quick 或 Multimedia，使用 Qt Widgets 预览和 md4c
渲染实现；完整版后端继续作为默认构建，两者共享窗口、文档、AI 和插件接口。

ThemePack 是数据型资源插件，目录说明见
[ThemePack](THEME_PACKS.md)。进程隔离 Tool 插件协议见
[Tool 插件](TOOL_PLUGINS.md)。

Skill 和 MCP 保持为宿主内的稳定能力层：Skill 只提供数据与提示词，
MCP 负责显式启动的本地 stdio 进程、工具发现和手动调用。两者都不依赖
Widget UI，具体协议与安全边界见应用说明和 [MCP 扩展](MCP.md)。

现有 19 套主题已经生成到 `plugins/themes/nebula-core-pack`。外部资源覆盖
同名 qrc 内置定义，主题包缺失时仍回退到内置资源。ThemePack 清单解析已提取
为 `Nebula::ThemePack`，其他项目可以直接复用，不依赖 Widget/QML 单例。

## 示例验证

[模块消费示例](../examples/module_consumer/) 同时验证两种路径：

```powershell
cmake -S . -B build -DNEBULA_BUILD_EXAMPLES=ON
cmake --build build --config Debug --target nebula_module_consumer

cmake --install build --config Debug `
  --component NebulaSDK `
  --prefix build/module-sdk
cmake -S examples/module_consumer -B build/module-consumer-installed `
  -DNEBULA_USE_INSTALLED_PACKAGES=ON `
  -DCMAKE_PREFIX_PATH="C:/Qt/Qt5.15.2/5.15.2/msvc2019_64;build/module-sdk"
```

[Markdown 编辑器应用](../apps/markdown_editor/) 则验证纯解析模块如何接入
真实界面。它将 `Nebula::MarkdownRuntime` 的可选插件和内置 md4c 回退接到
`QPlainTextEdit + QTextBrowser`，并演示实时预览、文件读写、格式工具栏和
安全链接处理：

```powershell
cmake -S . -B build
cmake --build build --config Debug --target nebula_markdown_editor
.\build\apps\markdown_editor\Debug\nebula_markdown_editor.exe
```

`QTextBrowser` 预览适配器属于应用显示层，Markdown 核心仍保持 UI 无关。其他
项目可以替换显示层，而不需要修改解析和插件运行时。
