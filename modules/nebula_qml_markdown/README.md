# Nebula QML Markdown

该模块把 Markdown 内容语义与具体聊天页面解耦，供独立 QML 前端和 Widget
混合界面共同使用。

```text
Markdown
  ↓ md4c / MarkdownRenderer（禁原始 HTML、移除图片）
安全 GFM HTML
  ↓ QmlMarkdownBlocks
paragraph / heading / list / quote / alert / code / table / math / rule
  ↓ QmlMarkdownFormatter
主题化 RichText（强调、链接、行内代码、任务标记、公式降级）
  ↓ MarkdownContentView + MarkdownBlock
可复用 QML 组件树
```

文件职责：

| 文件 | 职责 |
| --- | --- |
| `QmlMarkdownBlocks.*` | 将 Markdown 拆为稳定、可测试的块级数据；支持显式本地图片策略 |
| `QmlMarkdownFormatter.*` | 统一生成主题化行内 HTML 和公式可读文本 |
| `QmlSyntaxHighlighter.*` | 为 C/C++、QML、JS/TS、Python、Shell、SQL、JSON、CMake 等生成 RichText 高亮 |
| `QmlMessageModel.*` | 向 `ListView` 暴露正文、思考过程及其块模型 |
| `qml/MarkdownContentView.qml` | 内容视图入口，只接收块、主题令牌和交互回调 |
| `qml/MarkdownBlock.qml` | 段落、标题、列表、引用、提示、公式和分隔线 |
| `qml/MarkdownCodeBlock.qml` | 代码语言栏、行数、复制和可选择代码 |
| `qml/MarkdownTableBlock.qml` | GFM 表头、对齐、斑马纹和单元格选择 |

QML 原生路径不加载 Chromium、highlight.js 或 KaTeX，因此资源占用低、流式
更新稳定。完整数学排版和复杂 Mermaid 图表仍以 WebEngine 后端为准；QML
路径会将常用 LaTeX 命令转换为 Unicode 可读文本。任务项会携带文档级
`taskIndex`，由宿主决定是否允许回写；图片只有调用方显式选择
`ImagePolicy::AllowLocalFiles` 时才会生成图片块。
