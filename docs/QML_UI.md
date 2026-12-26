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
apps/nebula-qml/qml/
├── Main.qml                 # 独立 QML 主窗口、侧栏、消息流和输入区
├── ChatFeed.qml             # Widget 混合模式使用的完整消息流
└── ...                      # 主题感知控件和设置页

modules/nebula_qml_markdown/
├── qml/MarkdownContentView.qml # 两个前端共享的内容入口
├── qml/MarkdownBlock.qml       # 段落、标题、列表、引用、提示和公式
├── qml/MarkdownCodeBlock.qml   # 代码语言栏、行数、复制和高亮
├── qml/MarkdownDiagramBlock.qml # 原生流程图与思维导图
├── qml/MarkdownChartBlock.qml   # 原生柱状图、折线图与饼图
├── qml/MarkdownTableBlock.qml  # 可换行 GFM 表格
├── QmlMessageModel.*           # 正文和思考过程的消息角色模型
├── QmlMarkdownBlocks.*         # 语义块解析
├── QmlNativeMath.*             # 原生 TeX 子集到主题化 SVG 的排版
├── QmlMarkdownFormatter.*      # 主题化行内 HTML 与行内公式降级
└── QmlSyntaxHighlighter.*      # 不依赖 highlight.js 的轻量高亮
```

`QmlMessageModel` 对流式回答使用 `dataChanged` 增量更新，避免每个 token
都重置整个 ListView。Markdown 由 md4c 先做安全解析，再由
`QmlMarkdownBlocks` 拆分成标题、段落、引用、提示、嵌套/任务列表、代码、
表格、公式和分隔线块。两个 QML 页面共享 `MarkdownContentView`，不再各自
维护一套块渲染代码：

- 标题、段落、强调和链接使用可选择 QML RichText。
- 代码块使用独立卡片、语言标签、行数、复制按钮、保留空白和主题化语法
  着色；支持常见 C/C++、QML、JS/TS、Python、Shell、SQL、JSON、CMake 等语言。
- GFM 表格拆成真实 QML 行列单元格，包含边框、表头、对齐和斑马纹。
- GitHub Alert（NOTE/TIP/IMPORTANT/WARNING/CAUTION）使用独立提示卡片。
- 独立公式块通过原生 TeX 子集排版为矢量 SVG，支持堆叠分式、根号、上下标、
  矩阵、方程组和常用命令；行内公式把常用 LaTeX 命令转换为 Unicode。复杂
  LaTeX 环境或完整 KaTeX 字体排版仍以 WebEngine 后端为准。
- 常用 Mermaid/flowchart 流程图和 Markdown/Mermaid 思维导图使用 Qt Quick
  原生节点与连线绘制；`echarts` JSON 中的柱状图、折线图和饼图由 Canvas
  绘制。原生解析器不接受的语法继续显示为可复制、可高亮的代码块。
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
