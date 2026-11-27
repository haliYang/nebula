# 原实现审查与重构说明

审查对象是最初仓库中的 `DeepSeekClient.h/.cpp`。它是一个可运行的 DeepSeek 流式请求原型，但业务目标被固定为“根据描述生成 QSS”，网络、提示词和单一 UI 场景耦合较重，直接在其上叠加通用聊天功能会继续放大维护成本。

## 主要发现

| 等级 | 问题 | 影响 |
| --- | --- | --- |
| 高 | `generateQSS()`、`buildPrompt()` 与 QSS 场景硬绑定 | 新对话、历史消息和其他模型无法复用网络层 |
| 高 | 流式读取按行拼接，没有独立处理 CRLF、空事件、多行 `data:` 和 EOF 尾事件 | 合法 SSE 可能丢内容或解析失败 |
| 高 | HTTP 错误、流错误和普通网络错误在不同分支重复通知 | 可能出现重复错误、错误文本不完整或完成后仍报错 |
| 高 | 请求结束与 `deleteLater()` 的状态边界不清晰 | 取消或立即开始下一请求时，旧 `finished` 信号容易干扰新状态 |
| 中 | 云端模型在 `generateQSS()` 内被重新覆盖 | 设置对话框中的模型选择不生效 |
| 中 | `setModelName()` 通过 `"(cloud)"` 字符串猜测服务类型 | 配置行为依赖显示文本，模型名称改变后容易误判 |
| 中 | 每次只发送 system + user，没有对话历史 | 无法连续追问，上下文会丢失 |
| 中 | 无条件添加空 system 消息，缺少历史消息校验 | 部分兼容接口会拒绝空内容或角色不合法的消息 |
| 中 | API Key 没有明确的会话/持久化策略 | 容易误存密钥，或用户不清楚密钥来源 |
| 低 | 宏中 `DEEPSEEP` 拼写错误，默认模型与实际 API 命名不一致 | 增加配置和维护成本 |

## 重构方案

没有在旧类的私有字段上继续堆条件分支，而是保留并扩展原有使用场景：

1. 用 `ChatClient` 替换 `DeepSeekClient`。它接收 `ChatRequest`，不再知道 QSS、控件或界面文案。
2. 把 SSE 解帧独立为 `SseParser`，支持任意分块、CRLF、注释行、多行 `data:` 和无结尾空行的 EOF 刷新。
3. 明确每个请求只有一种结束路径：`completed`、`failed` 或 `canceled`，结束后统一释放 reply。
4. 把 HTTP 状态、API JSON 错误、流协议错误和网络错误映射为一条可读消息。
5. 引入 `Conversation`/`ChatMessage` 模型，发送完整会话；失败消息不进入下一次模型请求。
6. 用 `QSaveFile` 原子保存会话，用 `QSettings` 保存服务和输出参数。
7. Markdown 使用 md4c 转为安全 HTML，禁用原始 HTML、清理图片引用，只允许显式 HTTP/HTTPS 链接打开。

## 设计资源与主题

后续接入的 `design_token`、`theme_manager` 和 `src/themes` 资源进一步把界面颜色、字体、圆角和状态色从 QSS 中抽离：

- 复用现有 `DesignSystem` 解析 Tokens Studio 风格的 `$type/$value/$value-*` 数据。
- `resources/app.qss` 只保留 `{color.*}`、`{dimension.*}`、`{typography.*}` 引用。
- QSS 模板由 CMake 生成编译头文件，避免多配置构建复用旧的 `qrc_resources.cpp` 而导致只有 QGraphics 消息区换色。
- 运行时优先加载 EXE 同目录 `app.qss`，通过文件监听热更新；模板不可用时回退到编译期内置版本。
- `DesignThemeManager` 将旧主题的令牌映射到统一的 Nebula 语义契约，并补齐消息卡、代码块和错误状态等缺失令牌。
- 主题切换同时刷新 QApplication 调色板、窗口图标、QSS，以及消息卡内部的 Markdown 字符格式。
- 主题管理器采用由 `QApplication` 拥有的堆单例，避免静态 QObject 在应用对象之后析构导致 Debug 堆断言。

## 图形对话区

右侧消息流从 QWidget 纵向布局迁移到原生 QGraphicsView：

- `GraphicsMessageItem` 直接绘制气泡、阴影、操作区域和思考过程面板。
- Markdown 显示被拆为 `MarkdownDisplayItem` 接口，原生文本和 WebEngine 各自封装，避免解析后端与场景布局耦合。
- 用户消息右对齐，助手消息使用更宽的内容区域。
- 流式内容变化只触发当前消息和纵向布局的增量重算。
- 宽屏下消息区和输入区使用统一最大内容宽度并居中。
- 文本选择保留，但屏蔽 QGraphicsTextItem 的平台焦点虚线框。
- 空状态和快捷任务由场景项绘制。
- QGraphicsView 会拦截消息区右键事件，用安全的复制菜单代替 QGraphicsTextItem 默认上下文菜单。
- Widgets 仍用于侧栏、设置、输入框和对话框，输入法、焦点和键盘操作继续沿用成熟控件能力。

## 保留的行为

- 仍支持 DeepSeek 云端和 Ollama 本地接口。
- 仍支持流式输出和 `reasoning_content` 思考流。
- 仍可从 `DEEPSEEK_API_KEY` 环境变量读取密钥。
- 原有默认服务地址和常见模型仍然可用，但不再与 QSS 提示词绑定。

## 验证

- Debug 和 Release 均使用 Qt 5.15.2 + MSVC 2019 编译。
- `nebula_sse_tests` 覆盖分块 JSON、CRLF、多行 data、EOF 尾事件和 reset。
- `nebula_chat_tests` 启动本地 TCP 服务，覆盖流式内容/思考、非流式响应、HTTP 401 错误以及失败消息过滤。
- `nebula_design_tests` 验证多模式令牌加载、颜色解析，并确认 QSS 模板中的引用全部能由设计系统解析。
- `nebula_theme_tests` 实例化主题管理器并依次切换五套主题，验证 QSS 展开、旧主题映射和重复切换生命周期。
- `nebula_graphics_tests` 验证图形消息创建、Markdown/思考内容高度更新、主题切换和场景清理。
- 使用 Windows 原生 Qt 平台完成空状态和有消息状态的真实窗口截图检查。

未执行真实 DeepSeek/Ollama 在线请求，因为环境中没有对应凭据或已加载的 Ollama 模型；协议层已由本地 HTTP 集成测试覆盖。

