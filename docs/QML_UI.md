# QML 对话界面

项目现在同时提供两个前端，默认的 QWidget 版本没有被替换：

```text
build/Release/nebula.exe       # 原有 QWidget/QGraphicsView 界面
build/Release/nebula-qml.exe   # Qt Quick Controls 2/QML 界面
```

Widget 主窗口还提供第三种混合展示方式：在“设置与模型 → Markdown 渲染”
中选择“QML 原生块渲染（Widget 混合界面）”。此时侧栏、顶部栏、输入区和
设置窗口仍是 Widget，右侧消息区由一个共享 `QQuickWidget` 显示，不启动
WebEngine。它使用与独立 QML 前端相同的 md4c + QML 块渲染思路，但不是第二个
网络/会话控制器。

两个程序使用相同的 `QSettings`、会话 JSON、ChatClient、Markdown 解析器和
19 套内置主题及外部 ThemePack，因此可以在两个界面之间继续同一段对话。

![QML 对话主界面](qml-ui.png)

## QML 结构

```text
src/qml/
├── Main.qml                 # 主窗口、侧栏、消息列表和输入区
├── ChatFeed.qml             # Widget 混合模式使用的完整消息流
├── ChatScrollBar.qml        # 为变高消息委托实现的显式钳制滚动条
├── NebulaComboBox.qml       # 主题感知下拉框和选项悬停样式
├── QmlChatController.*      # 会话、网络、设置和主题桥接
├── QmlChatFeedAdapter.*     # Widget 会话到共享 QML 消息流的适配层
├── QmlMessageModel.*        # 面向 ListView 的消息角色模型
└── QmlMarkdownBlocks.*      # 原生 Markdown 块解析与语法着色
```

`QmlMessageModel` 对流式回答使用 `dataChanged` 增量更新，避免每个 token
都重置整个 ListView。Markdown 由 md4c 先做安全解析，再由
`QmlMarkdownBlocks` 拆分成标题、段落、引用、列表、代码和表格块：

- 标题、段落、强调和链接使用可选择 QML RichText。
- 代码块使用独立卡片、语言栏、复制按钮、保留换行缩进和主题化语法着色。
- GFM 表格拆成真实 QML 行列单元格，包含边框、表头和斑马纹。
- 用户消息和助手消息都使用同一套块渲染规则。

## 功能

- 会话新建、切换、删除和持久化。
- 用户/助手消息卡、可选中正文、复制、重新生成和错误提示。
- DeepSeek reasoning_content 思考过程与最终回答分区域显示。
- 流式输出、中断、模型下拉切换。
- 内置主题和外部 ThemePack 主题及背景图实时切换，并使用圆形遮罩切换动画。
- Widget 混合模式只创建一个 `QQuickWidget`；切回其他后端时由
  `QStackedWidget` 恢复原有 QGraphicsView，不销毁主题和会话状态。
- 侧栏折叠、拖动调整宽度和响应式内容列。
- 消息列最大宽度 1000px，在宽屏和全屏状态下保持居中。
- 流式回答会实时跟随新内容；滚轮、拖动滚动条或手势滚动都会暂停跟随，
  只有用户重新回到列表末尾时才恢复，避免阅读中途被强制拉到底部。
- 滚动条不依赖 Qt 5 的 `ListView.visibleArea` 位置映射，而是根据
  `contentY/contentHeight` 直接计算并钳制位置，避免变高 Markdown 委托导致
  滑块跑出轨道或向上拖动失效。
- 设置按钮直接打开与 Widget 版完全一致的 `SettingsDialog`，包含相同分类、
  连接配置、Markdown 选项、主题编辑和背景图配置。

![QML 打开的设置窗口](qml-settings.png)

## 构建与运行

```powershell
cmake --build build --config Release --parallel
.\build\Release\nebula.exe
.\build\Release\nebula-qml.exe
```

QML 版本支持与 Widget 版本相同的调试参数：

```powershell
.\build\Release\nebula-qml.exe `
  --data-file .\tests\data\markdown-showcase.json `
  --theme synthwave-bg-img
```

发布脚本会同时复制两个可执行文件，并通过 `windeployqt --qmldir src/qml`
部署 Qt Quick Controls 2 所需模块。
