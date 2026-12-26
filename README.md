# Nebula

Nebula 是一个基于 Qt、C++、QML 和 CMake 的桌面 AI 与 Markdown 工具集合。
项目通过 OpenAI Chat Completions 兼容接口连接 DeepSeek、本地 Ollama 或其他
兼容服务，并提供聊天客户端、Markdown 笔记编辑器、可复用模块和运行时插件。

项目目前包含三个可运行应用：

| 应用 | 目标 | 说明 |
| --- | --- | --- |
| Nebula Chat Widget | `nebula` | Widgets/QGraphicsView 版 AI 对话客户端 |
| Nebula Chat QML | `nebula_qml` | Qt Quick Controls 2/QML 版 AI 对话客户端 |
| Nebula Markdown Editor | `nebula_markdown_editor` | 多标签 Markdown 笔记编辑器 |

三个应用共享模型连接、会话、主题、图标、Markdown 解析和设置数据。聊天协议、
会话模型、Markdown 解析、图标目录和主题资源均已拆成独立 CMake 模块，其他
Qt 项目可以直接组合使用。

![Nebula Chat](docs/nebula-preview.png)

## Nebula Markdown Editor

`Nebula Markdown Editor` 是 `apps/markdown_editor` 下的独立桌面应用。它同时
作为 Markdown 模块的完整应用示例，展示如何将安全解析、插件运行时、多标签
文档、主题系统、设置页和 WebEngine 增强组合成实际编辑器。

![Nebula Markdown Editor](docs/markdown-editor-main.png)

仅预览模式下的代码行号、行高亮、任务列表、脚注、图片图注和 Mermaid：

![Markdown Editor 预览效果](docs/markdown-editor-preview.png)

### 编辑器能力

- 多标签 Markdown 文档：每个标签独立保存文件路径、撤销栈、光标、滚动位置
  和未保存状态；关闭程序后会恢复未关闭的文档标签。
- 支持新建、打开、保存、另存为和从系统文件管理器拖入 Markdown 文件。
- 源码栏提供行号、Markdown 语法高亮和本地图片插入；格式工具栏居中显示在顶部文档工具栏，并在纯预览模式下隐藏。
- 编辑、预览、分屏和实时预览四种布局模式的切换按钮位于各自视图的顶部工具栏；
  源码栏不再保留独立的重复标题行，工作区也不再嵌套空的 `appRoot` 容器。
- 标签页右键菜单提供单级动作“移动到另一侧视图”。分栏后，顶部标题栏
  的标签区域会按左右视图拆成两个独立区域；也可从右侧标签区域把标签移回左侧。
  左右视图的标签归属、顺序、活动标签和分栏尺寸会随会话保存并在下次启动恢复。
  两侧各有自己的顶部工具栏，
  可独立切换编辑、WebEngine/Qt/QML 预览和分屏布局；右侧标签复用左侧的样式、
  关闭按钮、未保存状态和溢出下拉菜单，点击任意一侧标签旁的空白处均可拖动窗口。
- 默认使用 `md4c + Qt WebEngine`，同时可以在 Qt 原生、md4c + Qt、
  md4c + WebEngine 和 QML 原生四种渲染后端间切换。
- 预览正文在宽屏下限制为 `1080px` 并居中，代码块和表格保持正文默认块宽。
- 全窗口支持主题切换动画、自绘无边框标题栏、DWM 圆角阴影和紧凑窗口按钮。
- 应用图标来自 `Nebula::Icons` 的 `ic_fluent_document_text`，同时嵌入 Windows
  EXE 资源和运行时多尺寸 `QIcon`。

### WebEngine 渲染增强

- highlight.js 代码语法高亮，支持语言标签、复制按钮、行号和指定行高亮。
- KaTeX 支持行内和块级数学公式，资源随应用离线打包。
- Mermaid 10.9.1 支持流程图等图表，提供缩放、恢复和 SVG 导出。
- GitHub Alerts 支持 `NOTE`、`TIP`、`IMPORTANT`、`WARNING` 和 `CAUTION`。
- 宽表格独立横向滚动，图片支持点击放大、图注和尺寸设置。
- 任务列表支持直接点击勾选，并回写 Markdown 源码。
- 脚注支持引用跳转、目标高亮和返回链接。
- 大纲树支持标题层级、条件虚线分支和当前章节跟随高亮。

### Markdown 扩展语法

代码围栏可以在语言后声明需要高亮的行：

````markdown
```cpp {2-3}
int first = 1;
int second = 2;
int third = first + second;
```
````

图片标题可以同时声明图注和尺寸：

```markdown
![架构图](images/architecture.png "系统架构|640x360")
```

支持以下尺寸写法：

```markdown
![示例](image.png "640x360")
![示例](image.png "图注|640x360")
![示例](image.png "图注;width=640;height=360")
```

Mermaid 图表：

````markdown
```mermaid
flowchart LR
    Markdown --> md4c
    md4c --> WebEngine
```
````

提示块和脚注：

```markdown
> [!NOTE]
> 这里是一段需要强调的说明。

正文脚注[^note]。

[^note]: 脚注内容。
```

### 笔记、导航与 AI

- 标题栏左侧提供知识库、搜索和 AI 对话三个入口，并可通过折叠按钮统一显示或
  隐藏左侧停靠窗组；最小化按钮左侧提供右侧停靠窗组开关。
- 知识库使用文件系统层级组织，支持新建、重命名、删除、资源管理器入口和
  节点右键菜单。
- 知识库树中的 Markdown 文件会在编辑区打开或切换到对应标签。
- Markdown 支持 `[[笔记]]` 双链、显示名、相对路径和标题锚点，可在预览或
  编辑区 `Ctrl+单击` 跳转，并通过关系图查看反向链接。
- 关系图谱提供可切换的 WebEngine Canvas 炫酷预览原型，用于验证动态星云、
  流光关系线和 GPU 友好交互效果，同时保留原生 Qt 图谱作为稳定回退。
- `NEBULA` 标签页将 Markdown 源码、实时预览和 AI 输入框组合在同一个页面中，
  用户消息及流式回复会持续追加到源码栏。
- AI 会话与主程序共享 `conversations.json`、Provider、模型和接口配置。
- “打开的标签”停靠窗以列表显示当前所有 Markdown、`NEBULA` 和设置标签。

### 设置与导出

底部状态栏左侧以左侧停靠窗开关开头，并提供知识库、搜索、AI 对话、关系图谱、
设置、主题、扩展、更新和版本历史入口；右侧连续提供
打开的标签、反链、出链和大纲控制，并以右侧停靠窗开关结尾。点击
设置按钮会打开唯一的“设置”标签页。设置页复用主项目的分栏设置界面：

1. 连接与模型
2. 对话行为
3. Markdown 渲染
4. 外观与背景

外观与背景页还提供“界面语言”选择，可跟随系统、使用简体中文或 English。
语言选择保存在本机设置中，重新启动编辑器后应用。英文界面由内置 Qt
翻译资源提供，未覆盖的插件内容会安全回退为原始语言。

![Markdown Editor 设置页](docs/markdown-editor-settings.png)

设置与主程序共享 `QSettings("Nebula", "Nebula Chat")`。保存后会同步连接参数、
AI 参数、Markdown 渲染后端和主题状态。`NEBULA` 与“设置”标签均支持单独关闭。

文件菜单支持：

- 导出 HTML：内嵌 KaTeX 字体、本地图片和渲染后的 Mermaid SVG，快捷键
  `Ctrl+Shift+H`。
- 导出 PDF：等待 WebEngine 完成渲染后打印为 A4 PDF，快捷键 `Ctrl+Shift+P`。

![Markdown Editor 图标](docs/markdown-editor-icon.png)

## Nebula Chat

Nebula Chat 面向代码解释、方案设计和改动审查，提供两个共享数据的桌面前端。

### 对话能力

- 流式增量输出，支持 DeepSeek `reasoning_content` 思考过程。
- 高频 SSE token 按固定帧率合并，只更新当前可见 Markdown 后端。
- 本地会话历史使用原子文件写入持久化，会话之间保留各自使用的模型。
- DeepSeek、Ollama 和自定义 OpenAI-compatible 接口预设。
- 支持取消请求、错误分类、消息复制和重新生成。
- API Key 支持当前会话、`QSettings` 保存或环境变量，默认不落盘。
- 阻止消息中的外部图片资源加载，仅允许显式 HTTP/HTTPS 链接打开。

### Markdown 显示

- Qt 原生 `QGraphicsTextItem`。
- md4c + `QTextDocument`。
- QML 原生 Markdown 块渲染。
- md4c + Qt WebEngine，集成 highlight.js、KaTeX 和卡片主题背景。

WebEngine 显示层已拆为动态插件，主程序只通过 `MarkdownWidgetApi` 和
`MarkdownGraphicsRuntime` 使用它。对比说明见
[Markdown 渲染后端](docs/MARKDOWN_RENDERERS.md)。

### 主题与窗口

- 设计令牌驱动的界面，内置 19 套主题。
- VS Code 与 Visual Studio 风格主题包，各含深色、浅色和蓝色主题。
- 外部 ThemePack 可声明普通主题和背景图主题，无需重新编译。
- 主题切换同步更新 QSS、调色板、图标、Markdown 渲染和圆形揭示动画。
- 支持 EXE 同目录外部 `app.qss` 热更新。
- 外观编辑器支持颜色、字体、字号、圆角、背景图、缩放方式和面板透明度。
- 自定义主题保存到用户数据目录，背景图片会复制到主题资源目录。

主题契约见 [设计资源与主题系统](docs/THEMES.md)，资源插件格式见
[ThemePack 主题资源插件](docs/THEME_PACKS.md)。

## 构建

### 环境要求

- CMake 3.16+
- 支持 C++17 的编译器
- Qt 5.15 或 Qt 6
- Qt 组件：Core、Gui、Widgets、Network、Sql、Svg、Qml、Quick、
  QuickControls2、QuickWidgets、WebChannel、WebEngineWidgets、Test

以下命令以 Qt 5.15.2、MSVC 2019 和 Visual Studio 2019 为例：

```powershell
cmake -S . -B build -G "Visual Studio 16 2019" -A x64 `
  -DCMAKE_PREFIX_PATH=C:/Qt/Qt5.15.2/5.15.2/msvc2019_64

cmake --build build --config Release --parallel
$env:PATH = "C:/Qt/Qt5.15.2/5.15.2/msvc2019_64/bin;$env:PATH"
```

程序输出位置：

```text
build/Release/nebula.exe
build/Release/nebula-qml.exe
build/apps/markdown_editor/Release/nebula_markdown_editor.exe
```

也可以只构建指定应用：

```powershell
cmake --build build --config Release --target nebula
cmake --build build --config Release --target nebula_qml
cmake --build build --config Release --target nebula_markdown_editor --parallel
```

### 独立构建 Markdown 编辑器

Markdown 编辑器也可以作为独立工程构建，只需保留仓库中的 `modules`、
`plugins` 和 `third_party` 目录：

```powershell
cmake -S apps/markdown_editor -B build/markdown-editor `
  -DCMAKE_PREFIX_PATH="C:/Qt/Qt5.15.2/5.15.2/msvc2019_64"

cmake --build build/markdown-editor --config Debug
.\build\markdown-editor\Debug\nebula_markdown_editor.exe
```

### 模块示例

`NEBULA_BUILD_EXAMPLES=ON` 会额外构建最小的模块消费示例：

```powershell
cmake -S . -B build -DNEBULA_BUILD_EXAMPLES=ON
cmake --build build --config Debug --target nebula_module_consumer
```

## 使用

### 模型连接

打开“设置与模型”或 Markdown 编辑器中的“设置”标签：

1. DeepSeek：选择 `DeepSeek API`，填写 API Key，模型可选
   `deepseek-chat` 或 `deepseek-reasoner`。
2. Ollama：选择“本地 Ollama”，先运行 `ollama serve`，再填写已经拉取的模型名。
3. 其他服务：填写完整的 `/chat/completions` 地址或基础地址。

也可以通过 `DEEPSEEK_API_KEY` 或 `OPENAI_API_KEY` 环境变量提供 API Key。
勾选“在本机设置中保存”会把 Key 以明文写入 Qt `QSettings`，共享电脑上建议关闭。

### 会话文件

聊天会话文件位置由 `QStandardPaths::AppDataLocation` 决定。也可以指定文件：

```powershell
.\build\Release\nebula.exe --data-file D:\data\conversations.json
```

Markdown 编辑器默认与主程序共享同一份 AI 会话和设置数据。

## 可复用模块

项目采用“模块优先、插件后置”的架构：

```text
Nebula::ChatCore          Qt Core + Network，消息、SSE 和 Chat Completions
Nebula::Icons             Qt Core + Gui，Fluent 图标目录、字体和 QIcon/QPixmap
Nebula::Conversation      Qt Core，会话模型与原子 JSON 持久化
Nebula::AppSettings       应用连接、模型和生成参数配置
Nebula::SettingsWidget    左侧分类、右侧页面的可嵌入设置界面
Nebula::MarkdownCore      Qt Core + Gui，安全 GFM 与随模块携带的 md4c
Nebula::MarkdownRuntime   Markdown HTML 插件优先与内置 md4c 回退
Nebula::PluginApi         Qt Core，Provider 动态插件接口
Nebula::PluginHost        Qt Core，插件发现和按需加载
Nebula::ToolHost          Qt Core，进程隔离 Tool 插件运行时
Nebula::ThemePack         Qt Core + Gui，ThemePack 清单与纯数据主题定义
Nebula::ThemeWidget       Widget 主题管理、动画、QSS 模板和设置组件依赖
Nebula::ProviderRuntime   ChatCore + PluginHost，插件优先的统一请求入口
```

模块可通过源码 `add_subdirectory` 或安装后的 `find_package` 接入。完整约束见
[可复用模块架构](docs/MODULES.md)，最小示例位于
[examples/module_consumer](examples/module_consumer/)。Markdown 的完整应用实现
位于 [apps/markdown_editor](apps/markdown_editor/)。

## 插件

- `nebula_provider_openai_compatible`：通过 `QPluginLoader` 按需加载，
  不依赖 Nebula 私有 UI 类。
- `nebula_markdown_md4c_plugin`：Markdown 到安全 HTML 的动态渲染能力，
  缺失时自动回退到内置 md4c。
- `plugins/themes/`：ThemePack 数据型资源插件，支持普通主题和背景图主题。
- `Nebula::ToolHost`：进程隔离 JSON-RPC 工具插件，包含请求 ID 校验和超时终止。
- `Nebula::McpRuntime`：本地 stdio MCP Server 配置、连接、工具发现和手动调用。
- `Nebula::SkillMarket`：静态 Skill 索引、下载和 SHA-256 校验。
- `Nebula::ExtensionRuntime`：沙箱 Web 插件的发现、安装、更新、启停和卸载。
- `Nebula::ExtensionMarket`：扩展市场索引、下载和 SHA-256 校验。
- `plugins/extensions/nebula-excalidraw/`：基于官方 Excalidraw 0.18.1 的离线
  官方适配插件。
- `plugins/extensions/nebula-office/`：离线只读 Word、Excel 和 CSV 文档预览插件。
- `plugins/extensions/nebula-mermaid/`：Mermaid 图表编辑器。
- `plugins/extensions/nebula-table/`：Markdown 表格编辑器。
- `plugins/extensions/nebula-markmap/`：Markdown 思维导图插件。
- `plugins/extensions/nebula-kanban/`：Markdown 任务看板插件。
- `plugins/extensions/nebula-sqlite/`：离线只读 SQLite 数据库查看插件。
- `plugins/extensions/nebula-marp/`：Marp Slides 幻灯片预览与 HTML 导出插件。
- `plugins/extensions/nebula-image/`：图片矩形、箭头、画笔和文字标注插件。
- `plugins/extensions/nebula-calendar/`：月历和每日笔记插件。
- `plugins/extensions/nebula-structured/`：JSON、YAML、TOML 图形化编辑插件。
- `plugins/extensions/nebula-data-explorer/`：CSV、Excel 和 JSON 数据分析插件。
- `plugins/extensions/nebula-git/`：当前文档 Git 历史、差异和版本另存插件。

Tool 协议见 [进程隔离 Tool 插件](docs/TOOL_PLUGINS.md)。
MCP 配置与安全边界见 [MCP 扩展](docs/MCP.md)。
Skill 市场与包格式见 [Skill 市场](docs/SKILL_MARKET.md)。
Web 插件协议、权限、市场与包格式见 [Nebula Web 扩展](docs/EXTENSIONS.md)。
Skill 参考文件与按需读取见
[Skill References 与资源](docs/SKILL_REFERENCES.md)。
文档 Skill 的交互、范围与写回保护见
[在 Markdown 文档中使用 Skill](docs/DOCUMENT_SKILLS.md)。

## 工程结构

| 路径 | 职责 |
| --- | --- |
| `apps/nebula-widget/` | Widget 版 Nebula Chat 桌面应用 |
| `apps/nebula-qml/` | QML 版 Nebula Chat 桌面应用 |
| `apps/markdown_editor/` | Nebula Markdown Editor 独立应用 |
| `apps/shared/` | 各桌面应用共享的图标和资源 |
| `modules/nebula_chat_core/` | OpenAI-compatible 请求、消息 DTO、SSE 和错误映射 |
| `modules/nebula_mcp_runtime/` | 本地 stdio MCP、工具发现与宿主调用 |
| `apps/markdown_editor/ai/McpToolBridge.*` | 将已连接 MCP 工具映射为 AI 工具并逐次审批 |
| `modules/nebula_icons/` | Fluent 图标字体、名称索引、光学尺寸和 Qt 图标渲染 |
| `modules/nebula_conversation/` | 会话与消息模型、原子持久化 |
| `modules/nebula_app_settings/` | 连接、模型、生成参数和密钥策略 |
| `modules/nebula_settings_widget/` | 可嵌入设置界面 |
| `modules/nebula_markdown_core/` | md4c、GFM 扩展、安全 HTML 和 Markdown 核心 |
| `modules/nebula_markdown_runtime/` | Markdown HTML 插件加载与内置回退 |
| `modules/nebula_theme_pack/` | ThemePack 清单解析、资源路径与主题数据 |
| `modules/nebula_theme_widget/` | Widget 主题管理器、主题动画、QSS 模板与回退资源 |
| `modules/nebula_provider_runtime/` | 插件优先、内置客户端回退的统一请求层 |
| `modules/nebula_skill_runtime/` | 本地和内置 Skill 发现、安装、启停与提示词上下文 |
| `modules/nebula_skill_market/` | 静态 Skill 市场索引、下载和完整性校验 |
| `modules/nebula_extension_runtime/` | 沙箱 Web 插件发现、安装、更新与权限元数据 |
| `modules/nebula_extension_market/` | Web 插件市场索引、下载与完整性校验 |
| `modules/nebula_relationship_graph/` | Markdown Wiki 链接与关系图谱解析 |
| `plugins/provider_openai_compatible/` | OpenAI-compatible 动态 Provider 插件 |
| `plugins/markdown_md4c/` | md4c Markdown HTML 动态渲染插件 |
| `plugins/markdown_webengine/` | WebEngine Markdown 显示插件 |
| `plugins/themes/` | 内置及 VS Code、Visual Studio 风格主题包 |
| `plugins/tools/echo_tool/` | 进程隔离 JSON-RPC Tool 插件示例 |
| `examples/module_consumer/` | 源码组合与安装包消费最小示例 |
| `third_party/highlight/` | highlight.js 11.12.0 及 BSD-3-Clause 许可证 |
| `third_party/katex/` | KaTeX 0.19.1、数学字体及 MIT 许可证 |
| `third_party/mermaid/` | Mermaid 10.9.1 及 MIT 许可证 |
| `tests/` | 核心、主题、图标、设置、插件和集成测试 |

## 测试

构建完成后运行：

```powershell
ctest --test-dir build -C Release --output-on-failure
```

Markdown 编辑器相关的常用测试：

```powershell
ctest --test-dir build -C Release `
  -R "nebula_(markdown|icons|theme|settings)_tests" `
  --output-on-failure
```

## 打包

Release 构建完成后可以运行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\package.ps1 `
  -Configuration Release `
  -QtBin C:\Qt\Qt5.15.2\5.15.2\msvc2019_64\bin
```

脚本会调用 `windeployqt` 部署 Qt 运行库，并把无 UI 模块安装到
`dist/nebula-sdk`，供其他项目通过 CMake package 接入。

## 文档

- [可复用模块架构](docs/MODULES.md)
- [Markdown 渲染后端](docs/MARKDOWN_RENDERERS.md)
- [主题系统](docs/THEMES.md)
- [ThemePack 主题资源插件](docs/THEME_PACKS.md)
- [QML 对话界面](docs/QML_UI.md)
- [QGraphicsView 对话区](docs/GRAPHICS_VIEW.md)
- [进程隔离 Tool 插件](docs/TOOL_PLUGINS.md)
- [MCP 扩展](docs/MCP.md)
- [Skill 市场](docs/SKILL_MARKET.md)
- [Nebula Web 扩展](docs/EXTENSIONS.md)
- [Skill References 与资源](docs/SKILL_REFERENCES.md)
- [在 Markdown 文档中使用 Skill](docs/DOCUMENT_SKILLS.md)
- [应用自动更新](docs/UPDATE_SYSTEM.md)
- [反链与出链关系面板](docs/BACKLINKS_OUTLINKS.md)
- [选中文本翻译](docs/SELECTION_TRANSLATION.md)
- [第三方组件与许可证](THIRD_PARTY_NOTICES.md)

当前版本包含本地 stdio MCP，但仍不包含 HTTP/SSE MCP、代码工作区索引、
多标签并行 AI 请求或 token 计费统计。
第三方组件及许可证边界以 [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)
为准。
