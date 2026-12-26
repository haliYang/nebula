# Markdown 渲染后端

项目现在提供四种可切换的 Markdown 渲染方案，可在“设置与模型 → Markdown 渲染”中选择。

## 1. Qt 原生 Markdown

标识：`qt`

直接调用：

```cpp
document->setMarkdown(markdown, QTextDocument::MarkdownDialectGitHub);
```

这是项目最初的实现，依赖 Qt 自带的 CommonMark/GFM 子集。优点是依赖最少、启动最快；缺点是表格样式、任务列表和复杂 HTML 支持有限。

![Qt 原生 Markdown](markdown-qt.png)

## 2. md4c + QTextDocument

标识：`md4c`，默认方案。

流程：

```text
Markdown
  ↓ md4c v0.6.0
HTML
  ↓ QTextDocument::setHtml()
QGraphicsTextItem
```

md4c 使用 MIT 许可证，提供更稳定的 CommonMark/GFM 解析。Qt 仍使用原生富文本绘制，因此启动和内存开销较小。

Markdown Editor 会在把 md4c HTML 交给 `QTextDocument` 前生成适合 Qt
富文本引擎的内联样式，以改善与 WebEngine 的视觉一致性：

- 标题层级、段落间距、引用块和 GitHub Alert 使用主题化前景与背景。
- 表格提供边框、表头背景和交替行色。
- 代码块显示语言栏、主题背景、边框和指定行高亮，并复用 QML 渲染器的
  轻量语法着色；支持 C/C++、QML、JavaScript/TypeScript、Python、Shell、
  SQL、JSON、CMake 等常见语言。
- 任务列表保留完成状态标记，图片支持标题图注和 Markdown 中声明的尺寸。
- 脚注区域使用分隔线和弱化文字颜色，公式源码使用等宽样式显示。

Qt 富文本终究不等同于浏览器：不支持 JavaScript、KaTeX 排版、Mermaid、
圆角和布局动画，因此完整网页级效果仍应使用 WebEngine；md4c + Qt 的目标是
在低依赖、低开销的前提下覆盖常用文档排版。

安全策略：

- 禁用原始 HTML block/span。
- 移除 Markdown 图片，防止文件或远程资源加载。
- 链接点击只允许 HTTP/HTTPS。
- 任务列表复选框转换为文本符号，避免 Qt 忽略 HTML input。

![md4c + QTextDocument](markdown-md4c.png)

## 3. md4c + Qt WebEngine

标识：`webengine`。

流程：

```text
Markdown
  ↓ md4c v0.6.0
HTML
  ↓ Qt WebEngine / Chromium
完整 HTML + CSS 排版
```

消息内容通过 `QWebEngineView` 嵌入 `QGraphicsProxyWidget`。这一方案不复制
VNote 的 LGPL 渲染器，而是使用同一套宽松许可组件组成自己的显示层：

- `md4c` 负责 CommonMark/GFM 解析和安全 HTML。
- `highlight.js` 负责围栏代码块的语法着色和语言识别。
- `KaTeX` 负责 `$...$`、`$$...$$` 以及 `\(...\)`、`\[...\]` 数学公式。
- Qt WebEngine/Chromium 负责网页布局、字体排版和主题 CSS。

WebEngine 模式还提供代码块语言栏和复制按钮、表格斑马纹、引用块、标题分隔线、
任务列表标记，以及随设计令牌切换的文字、代码、边框和强调色。回复正文和
思考面板会分别使用所属卡片的表面色，避免 Chromium 与 QGraphics 合成后产生
可见底色差异。

代价：

- 发布包会明显增大。
- 内存和启动开销更高。
- 每条包含正文/思考的消息可能各自拥有 WebEngine 内容区。
- 需要部署 `QtWebEngineProcess`、资源文件和平台插件。

安全限制：

- 页面只加载已经由 md4c 处理并移除图片的本地 HTML。
- 原始 HTML block/span 被禁用，三方脚本和字体均来自应用内嵌资源。
- 禁止访问本地文件和远程资源。
- 用户点击链接时由 Qt 打开 HTTP/HTTPS，WebEngine 页面本身不跳转。
- 禁用 WebEngine 默认右键菜单，继续使用应用自己的消息复制菜单。

![md4c + Qt WebEngine](markdown-webengine.png)

同一页面在运行中切换到 Nebula Dark 后，消息内容、代码块、表格和公式会一起
刷新，而不只是外层 Widget 换色：

![WebEngine 深色主题](markdown-webengine-dark.png)

## 4. QML 原生块渲染（Widget 混合界面）

标识：`qml`。

该方案保留 Widget 主窗口的侧栏、顶部栏、输入框和设置窗口，只把右侧消息展示
区切换为一个 `QQuickWidget`。整个会话由同一个 QML `ListView` 承载，既不会
为每条消息创建一个 Quick 场景，也不会启动 WebEngine。

```text
QWidget 主窗口
├── 侧栏 / 顶部栏 / 输入区                         Widget
└── QStackedWidget
    ├── GraphicsChatView                         原有 QGraphicsView
    └── QQuickWidget + ChatFeed.qml              混合 Markdown 消息流
```

`QmlChatFeedAdapter` 只复制 Widget 已经维护的当前会话、流式状态和语义主题
颜色，不拥有第二份会话或网络状态。网络请求、取消、重新生成和历史持久化仍由
`MainWindow` 负责；QML 只把复制、重新生成和滚动意图传回。

渲染流程：

```text
Markdown
  ↓ md4c v0.6.0（禁 HTML、移除图片）
安全 GFM HTML
  ↓ QmlMarkdownBlocks
段落 / 标题 / 列表 / 引用 / 表格 / 代码块
  ↓ QML ListView
可选择 RichText、表格单元格和主题化代码卡片
```

特点：

- 使用一个 `QQuickWidget`，历史消息共享同一 QML 引擎和消息模型。
- 正文、思考过程、代码和表格都通过共享 `MarkdownContentView` 组件显示，
  独立 QML 前端与 Widget 混合界面不再复制块渲染代码。
- 块模型覆盖标题、嵌套/任务列表、引用、GitHub Alert、代码、GFM 表格、
  公式和分隔线；块内文字仍可选择。
- 代码由 `QmlSyntaxHighlighter` 使用主题色轻量着色并保留换行、缩进，
  覆盖常见 C/C++、QML、JS/TS、Python、Shell、SQL、JSON 和 CMake 代码，
  不加载 highlight.js。
- 独立公式块由原生 TeX 子集排版为矢量 SVG，支持堆叠分式、根号、上下标定位、
  矩阵、方程组、重音和常用运算符；行内公式把常用 LaTeX 命令转换为 Unicode
  可读文本。需要任意 LaTeX 环境或完整 KaTeX 排版时仍应选择 WebEngine；
  QML 路径的定位是接近网页渲染的常见聊天内容效果，同时避免 Chromium
  的生命周期和资源成本。
- QML 路径还提供无 WebEngine 的常用图表子集：Mermaid/flowchart 流程图、
  Markdown/Mermaid 思维导图，以及 ECharts JSON 中的柱状图、折线图和饼图。
  无法识别或超出子集的源码会完整回退为代码块；完整 Mermaid、PlantUML、
  Graphviz 和 ECharts 配置仍由 WebEngine 扩展负责。
- 消息列最大宽度约 1000px，宽屏和全屏时居中，不在右侧面板内铺满。
- 流式 token 通过 `dataChanged` 增量刷新当前消息，并支持自动跟随和主动滚动打断。
- 不依赖 WebEngine；因此切换主题、滚动和右键文本操作不会进入 Chromium 生命周期。

同一套 `Nebula::QmlMarkdown` 也用于 Markdown Editor 的“QML 增强”预览。
编辑器显式启用的本地图片会被解析成 QML 图片块；任务标记可回写源码，
标题元素通过稳定的 `markdownHeadingN` 对象名支持大纲跳转。聊天模块仍使用
默认图片策略，避免模型输出触发本地文件访问。

Markdown Editor 还支持独立的 HTML 和纯文本笔记类型。HTML 笔记不经过
Markdown 解析器，而是由 WebEngine 直接加载原始 HTML，因此完整保留 HTML、
CSS 和文档内脚本；按钮、脚本更新、锚点和同目录页面跳转保持可交互，
并支持地址栏、前进、后退、刷新和回到本地源码。HTTP/HTTPS 网页会在 HTML
预览的 WebEngine 中直接访问，而不是转到系统浏览器。相对资源以笔记目录为基准解析。纯文本笔记同样使用
WebEngine 展示，但内容会先经过 HTML 转义并放入 `<pre>`，不会把 `#`、
`**`、`<strong>` 等内容解释成格式。

## 增量更新

WebEngine 页面首次加载或主题切换时重新构建完整 HTML；流式阶段只在 JavaScript
中更新 `#content.innerHTML`，随后测量 `scrollHeight`，将高度回传给
`GraphicsMessageItem` 重新排版。代码节点带一次性高亮标记，避免合并多次
流式回调时重复执行 highlight.js；md4c 输出的 `<x-equation>` 节点直接交给
KaTeX 渲染，因此不会因为只扫描文本分隔符而漏掉公式。

代码字号读取主题中的 `typography.sizeCode`（当前为 10pt），不再沿用工具栏
的 8.5pt 小字号。`QGraphicsProxyWidget` 内的 WebEngine 会截获滚轮事件，
因此嵌入视图在事件进入 Chromium 前把它转交给外层 `QGraphicsView`；鼠标位于
代码、表格或正文上时仍可滚动整个对话。

## 选择建议

| 需求 | 推荐 |
| --- | --- |
| 最低资源占用，行为最接近旧版 | `qt` |
| 通用代码聊天、解析质量和开销平衡 | `md4c` |
| 希望保留 Widget 外壳，同时获得 QML 卡片、选择和高亮效果 | `qml` |
| 需要语法高亮、数学公式和网页级排版 | `webengine` |

