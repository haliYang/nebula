# Nebula::MarkdownCore

无 UI 的 Markdown 安全解析模块。md4c 与许可证随模块一起保存，调用方不需要
自行准备解析器。

## 能力

- CommonMark/GFM、表格、任务列表、删除线和 LaTeX 数学语义节点。
- 禁用原始 HTML，移除图片资源，避免本地文件和远程 URL 被自动加载。
- 生成可交给任意 UI 层的安全 HTML。
- 可选地把 Markdown 写入 `QTextDocument`。

```cpp
#include <nebula/markdown/MarkdownRenderer.h>

const QString html = MarkdownRenderer::toHtml(markdown);
```

聊天场景默认移除图片。本地编辑器需要显示用户选择的图片时，可以显式设置
图片策略和相对路径基准：

```cpp
MarkdownRenderer::RenderOptions options;
options.imagePolicy =
    MarkdownRenderer::ImagePolicy::AllowLocalFiles;
options.baseUrl =
    QUrl::fromLocalFile(QStringLiteral("E:/notes/"));

const QString html = MarkdownRenderer::toHtml(markdown, options);
```

该策略只保留存在且扩展名受支持的本地图片，远程 URL、data URL 和缺失文件
仍会被移除。

依赖只有 Qt Core、Qt Gui 和模块内置的 md4c，不依赖 Widgets、QML 或
WebEngine。
