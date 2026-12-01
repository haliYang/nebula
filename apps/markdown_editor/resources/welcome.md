# 用 Markdown 记录想法

这是一个直接复用 `Nebula::MarkdownRuntime` 和 `Nebula::QmlMarkdown` 的独立示例。左侧输入 Markdown，右侧由共享的 QML 语义块渲染器实时显示。

> 模块负责解析，示例只负责编辑器交互和显示适配。
>
> 预览区右上角可以切换 Qt 原生、md4c + Qt、WebEngine 和 QML 增强四种后端。

## 可以试用的格式

新建或选择“新建笔记”时，可以选择 Markdown、HTML 或纯文本类型。
使用 `[[知识库笔记]]` 或 `[[知识库笔记|显示名]]` 可以建立可跳转的双链。

左侧源码按标题级别、任务状态、表格、链接、强调和代码语言分层着色。

- **粗体**、*斜体*、~~删除线~~ 和 `行内代码`
- 任务列表：
  - [x] 打开示例工程
  - [ ] 写下第一条笔记
- 链接：[Qt 官网](https://www.qt.io)
- 图片：点击工具栏中的“图片”可以选择本地图片并插入

### 代码

```cpp {3-4}
#include <nebula/markdown/MarkdownRenderer.h>

const QString html =
    MarkdownRenderer::toHtml(markdown);
```

### 表格

| 能力 | 状态 | 说明 |
| --- | :---: | --- |
| GFM 解析 | 完成 | 表格、任务列表、删除线 |
| 安全 HTML | 完成 | 禁止原始 HTML，移除图片 |
| 动态插件 | 可选 | 缺失时自动回退到内置 md4c |

### 图表与提示

> [!TIP]
> QML 增强与 WebEngine 预览中的代码块都支持语言标签与一键复制；任务标记可以直接点击回写源码。

```mermaid
flowchart LR
    Markdown --> md4c
    md4c --> WebEngine
    WebEngine --> Preview
```

> [!NOTE]
> 点击预览中的图片可以放大查看；按 `Esc` 或点击遮罩关闭。

图片可以在标题中声明图注和尺寸，例如：
`![示例图片](image.png "示例图注|320x180")`。

脚注也可以直接使用[^usage]。

[^usage]: 脚注支持跳转与返回，并在文档末尾自动汇总。

---

按 `Ctrl+B`、`Ctrl+I` 或 `Ctrl+K` 可以快速插入常用格式。
