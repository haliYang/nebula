# QGraphicsView 对话区

右侧会话区已经切换为原生 `QGraphicsView` 实现。它使用场景坐标排版消息，而不是把 `QWidget` 消息卡放进 `QGraphicsProxyWidget`。

## 实现结构

```text
GraphicsChatView
├── GraphicsEmptyStateItem
└── GraphicsMessageItem
    ├── GraphicsMarkdownItem       # 正文
    └── GraphicsMarkdownItem       # 思考过程
```

- `GraphicsChatView` 负责场景、自动跟随滚动、窗口缩放后的重新排版和主题背景。
- `GraphicsMessageItem` 自行绘制圆角背景、边框、阴影、身份标签、复制/重试操作和思考过程面板。
- `MarkdownDisplayItem` 定义可替换的显示接口；原生模式使用 `QTextDocument`，WebEngine 模式使用 `QWebEngineView`。
- `GraphicsMarkdownItem` 支持 Qt 原生 Markdown 与 md4c HTML 两种后端。
- `WebEngineMarkdownItem` 将 md4c HTML 交给 Chromium 排版，用
  highlight.js/KaTeX 增强代码和公式，并通过 JavaScript 测量内容高度。
- 用户消息最多占可用宽度的 80% 并右对齐，助手消息最多 960px，适合代码和表格类内容。
- 对话与输入区共享一个最大 1028px 的内容列，宽屏时在右侧区域居中。
- 文字支持鼠标选择，但绘制时会移除平台焦点虚线框；HTTP/HTTPS 链接可点击打开。
- 图形区直接读取主题令牌，QWidget 外壳则使用由同一模板展开后的全局 QSS。
- 主题切换时通过独立的 `ThemeTransition` 覆盖层播放圆形揭示动画，新主题在下一帧异步应用。
- 消息区右键会打开受控的“复制消息/复制回答”菜单，右键事件不会继续进入 QGraphicsTextItem 的默认菜单路径。

![图形空状态](graphics-empty.png)

![折叠侧栏](sidebar-collapsed.png)

![md4c GFM 渲染](markdown-showcase.png)

## 视觉效果

卡片背景、阴影、角色间对齐、思考过程折叠和空状态都由场景项直接绘制，因此可以获得传统 QWidget 纵向布局不容易实现的细节。它不是“换一个控件就自动变好看”，效果来自以下针对性实现：

1. 分离用户和助手气泡的宽度、对齐与层次。
2. 原生绘制阴影和圆角，避免多层透明 Widget。
3. 对插入消息和流式增长做增量重排。
4. Markdown 文档与主题令牌一起刷新。
5. 图形空状态使用可点击卡片，而不是固定表单控件。
6. 全屏时限制内容列宽度，避免消息长时间拉伸到整块屏幕。

## 取舍

`QGraphicsView` 适合当前消息流，但不意味着所有界面都应该迁移：

- 文本编辑、表单和按钮仍保留 Qt Widgets，输入体验更稳定。
- 图形项的无障碍、键盘焦点和输入法需要额外实现。
- Markdown 解析由 md4c 负责，`QTextDocument` 只负责 HTML 富文本排版。
- 超长历史如果需要数千条消息，应进一步加入可见区域裁剪或分页。

当前版本保留完整历史在场景中，适合轻量对话工具，并针对流式内容只重新排版当前消息。

