# Nebula Markdown Editor

这是一个独立的 Qt Widgets 程序，也是 Nebula Markdown 模块的完整应用实现。
应用采用左右分栏的编辑器布局：

- 左侧是带行号和 Markdown 语法高亮的源码编辑器，格式工具栏居中显示在顶部文档工具栏。
- 源码编辑区、Live Editor 和 WebEngine Markdown 预览默认使用 130% 内容缩放。
- 源码编辑区和 QML 增强预览都支持 `Ctrl+滚轮` 缩放：向上滚动放大、向下滚动
  缩小，按 10% 步进，范围为 50%–300%；源码区的制表符宽度和行号栏同步调整，
  QML 预览的正文、表格、公式和图表会整体缩放并保持滚动位置。
- 源码高亮按标题级别、引用、列表/任务状态、表格行列、链接组成、图片、
  删除线、标记、公式和脚注分层；围栏代码会识别常见语言，并对关键字、
  字符串、数字、注释与标签使用不同主题色。
- 顶部格式工具栏提供“AI 处理”入口，点击后在主窗口右侧打开“润色”
  停靠窗；可对当前选区或整篇文档应用已启用 Skill。该停靠窗仅在编辑模式显示，
  并与“打开的标签”组成右侧标签组。
- 润色结果默认使用 WebEngine 渲染，并可切换“渲染 / 源码 / 原文 / 差异”；
  渲染方式会记忆到应用设置。
  替换结果先显示原文、AI 结果和逐行差异，并在文档或选区变化时拒绝过期写回。
- Markdown 格式操作位于顶部文档工具栏的空白区域中央，优先使用
  `Nebula::Icons` 中对应的 Fluent 图标；悬停可查看完整操作说明。纯预览模式会
  隐藏整条格式工具栏，编辑、分屏和所见即所得模式则继续显示；空间不足时后段
  操作会收纳到工具栏末端的扩展菜单。
- 格式工具栏的保存按钮旁提供撤销和重做按钮，直接操作当前标签页的编辑器
  历史；按钮可用状态会随当前文档的撤销栈更新，切换标签页不会串用历史。
- 高亮快捷按钮只插入标准 Markdown 语法 `==文字==`；再次从选区或光标所在
  高亮上触发同一按钮会移除两侧的 `==`，不会向源文档写入 HTML 或 CSS。
- “更多操作”菜单可以启用选中文本翻译；在源码区或预览区选中英文后，可在
  选区附近点击“翻译成中文”，结果支持复制，源码区还可替换原文。该功能默认关闭。
- 左侧活动栏下方的主题按钮使用 `Nebula::Icons`
  的 Fluent 图标，并隐藏菜单指示箭头；导航切换、布局和窗口按钮的图标
  颜色会随当前主题重新生成。
- 左侧导航按钮选中时只显示强调色竖线，不增加背景色；标题栏的“打开的标签”
  按钮选中时同样保持透明背景。
- 右侧通过 `Nebula::MarkdownRuntime` 实时渲染预览。
- 预览区可以在 Qt 原生、md4c + Qt、md4c + WebEngine 和 QML 增强四种
  后端之间切换。
- md4c + Qt 后端会将 md4c HTML 转换为 Qt 富文本支持的内联样式，提供主题化
  标题与段落、引用和 Alert、带表头/边框/交替行色的表格、代码语言栏和轻量
  语法着色、任务状态、图片图注与尺寸以及脚注样式。JavaScript 图表、KaTeX
  完整排版等网页级能力仍由 WebEngine 后端提供。
- QML 增强后端复用 `Nebula::QmlMarkdown` 的语义块渲染器：标题、嵌套/任务
  列表、引用、GitHub Alert、代码高亮、GFM 表格、公式、图片、分隔线以及
  可选择正文均由共享 `MarkdownContentView` 绘制。
- QML 原生绘图不依赖 WebEngine：`mermaid`/`flowchart` 中的常用流程图、
  Markdown/Mermaid 思维导图，以及 `echarts` JSON 中的柱状图、折线图和饼图
  直接使用 Qt Quick 与 Canvas 绘制；超出原生子集的语法自动回退为带复制按钮
  的源码块。
- QML 的 `$$`、同行 `$$...$$` 和 `\[...\]` 独立公式由内置 TeX 子集排版为
  矢量 SVG，支持堆叠分式、根号、上下标定位、矩阵、方程组、常用运算符和重音；
  行内 `$...$` 仍使用 Unicode 降级显示。
- QML 预览中的任务标记可点击并回写源码，代码块可复制；主题、标题跳转、
  编辑滚动比例和本地图片策略继续使用编辑器现有实现。
- WebEngine 后端使用项目内置的 highlight.js 对围栏代码块进行语法高亮，
  并使用 KaTeX 渲染 `$...$`、`$$...$$`、`\(...\)` 和 `\[...\]` 数学公式；
  脚本、样式和字体均从 `third_party/web_assets.qrc` 加载。
- WebEngine 预览还提供 Mermaid 10.9.1 图表、代码块行号与行高亮、语言标签、
  复制按钮、可交互任务列表、脚注、图片图注和尺寸、宽表格横向滚动、图片
  点击放大，以及 `> [!NOTE]` 等 GitHub Alerts 提示块；Mermaid 资源和许可证
  均随程序离线打包。
- Markdown 支持 `==高亮==`、安全的原始 HTML，以及 `mindmap`、`flowchart`
  和 `mermaid` 图表代码块。`graphviz`/`dot` 会转换为 Mermaid 关系图，
  `plantuml` 支持常用的时序图、类图、思维导图和顺序流程子集。
- `echarts` 代码块接收 JSON 配置并离线渲染 ECharts 5.5.1 数据图表；运行时、
  主题配色和 Apache-2.0 许可证随应用打包，不依赖 CDN。
- “文件”菜单和文档标签菜单支持导出独立 HTML、PDF 和 Word。HTML 会内嵌
  KaTeX 字体、本地图片和已渲染的 Mermaid SVG；HTML、PDF、Word 的快捷键
  分别为 `Ctrl+Shift+H`、`Ctrl+Shift+P` 和 `Ctrl+Shift+D`。Word 使用
  独立的离线 Python worker 生成可编辑 `.docx`，公式写为 Word 原生 OMML，
  Mermaid 等图表按需预渲染为打印级 PNG；表格、图片、列表和分页使用页面
  约束，暂不能原生表达的内容会保留为可读文本并显示警告。
- 上方文档工具栏最右侧的“更多操作”菜单提供渲染模式和 WebEngine 开发者工具；
  开发者工具也可按 `F12` 切换，切换到其他渲染模式时会自动隐藏。开发者工具关闭
  时会同时解除 Chromium Inspector，避免继续显示视口尺寸浮标。顶部工具栏保留
  “更多操作”按钮，查看模式切换组也位于各自视图的顶部文档工具栏。
- 支持新建、打开和保存 Markdown、HTML、纯文本、JSON、XML 文件，并可直接
  打开 PDF 文档、常见图片和视频；Markdown 提供粗体、斜体、链接、标题、
  列表、任务列表、代码块、表格和分隔线等快捷操作。
- 支持多标签页同时编辑多个 Markdown 文档；每个标签独立保存文件路径、
  撤销栈、光标、滚动位置和未保存状态，标签可拖动排序和单独关闭。
- 标签页右键菜单可在双编辑视图中移动普通文档。分栏后，顶部标题栏
  标签区域按左右视图拆成两个独立区域；左右视图分别保留当前标签、光标和滚动
  位置与顶部工具栏，可独立切换源码和预览布局。右侧关闭或移回标签后自动恢复
  左侧原布局。右侧标签复用左侧的标签外观、关闭按钮、未保存状态和溢出下拉菜单，
  且两侧标签栏旁的空白区域都支持拖动窗口。
- 大纲、反链和出链始终跟随当前激活的左右视图及其活动标签；点击任一侧已选中的
  标签也会把该侧切换为当前活动视图。
- 标题栏标签页采用浏览器式顶部圆角造型，相邻标签直接贴合；
  第一个标签会随左侧停靠窗宽度动态对齐编辑/预览区左边缘。标签数量按标题栏
  实际可用宽度动态调整，新建、打开的标签和窗口按钮位置保持固定；
  超出可用空间的标签通过标签组末尾的下拉菜单切换。
- 自绘标题栏左端显示应用程序图标；右侧视图拥有独立的“更多操作”按钮，
  左右按钮各自打开独立菜单，标签关闭、移动、保存、导出、重命名、开发者工具
  和选中文本翻译等动作均作用于所属视图。底部字符数、行数和文档大小随当前激活
  视图及其标签实时更新。
- 中心窗口顶部提供文档工具栏，并与编辑/预览内容区组成垂直布局：左侧前进/
  后退按钮按标签访问历史导航，并在按钮后显示当前文档名称；右侧放置查看模式
  切换组和更多选项。渲染模式与 WebEngine 开发者工具收纳在更多选项菜单中。
- 标签前进/后退记录实际访问顺序，而不是按标签栏序号切换。例如依次访问
  A、C 后，后退会回到 A；从 A 打开链接 B 后，后退会回到 A。后退后再选择
  新标签会清除原有前进分支；标签拖动排序或关闭不会使历史指向错误文件。
- 首次启动且没有可恢复会话时，会打开内置的编辑器 `README.md`，而不是创建
  未命名文档。关闭全部标签后会显示空白工作区占位页，可直接新建文档或打开
  文件；该空状态也会随会话恢复，不会在下次启动时重新生成未命名标签。
- 编辑器采用单实例运行。通过文件关联、资源管理器或命令行再次打开文件时，
  新文件会转发给已有窗口并打开为标签页，不会重复启动编辑器进程。
- 文档标签页支持右键菜单：关闭当前、全部、其他、左侧或右侧标签页，
  另存为、导出 HTML、导出 PDF、复制文件路径、打开文件所在目录，以及重命名
  和删除文件。更多选项按钮复用同一动作集合；删除文件使用红色图标和文字，
  并固定在菜单最下方。
- 支持从系统文件管理器拖入一个或多个支持类型的文档，并在独立标签页中打开。
- 关闭程序时会保存所有未关闭标签、当前标签、左右视图中的标签归属与顺序、
  两侧活动标签和查看模式、左右分栏尺寸、停靠窗位置与显示状态以及当前主题；
  下次启动自动恢复。未命名和未保存标签会连同内容、标题与修改状态一起恢复。
- 右侧“打开的标签”停靠窗以列表显示当前所有标签，点击列表项即可切换文档；
  标题栏“打开的标签”切换按钮左侧提供与 `Ctrl+N` 等效的新建按钮；
  每一项右侧使用与文档标签页一致的关闭图标。左键点击切换文档，右键显示
  关闭当前/全部/上方/下方标签页以及打开所在路径菜单，右键不会切换当前文档。
- 支持通过工具栏选择本地图片，插入相对路径 Markdown，并在四种预览后端
  中显示。
- Markdown 图片支持安全的 Base64 Data URL（PNG、JPEG、GIF、WebP、BMP、
  ICO 和 SVG），可直接显示 Excalidraw、Nebula Canvas 等插件插入的图片；
  远程 URL 和非图片 `data:` 内容仍会被过滤。
- 剪贴板中只有图片时，可直接粘贴到 Markdown。已保存文档会在同名
  `.assets/` 目录创建 PNG；未保存文档的小图片使用 Base64，大图片写入
  应用缓存目录并插入本地路径。带有文本或 HTML 的普通剪贴板内容仍按文本粘贴。
- 复用项目的 `DesignThemeManager` 和 ThemePack；状态栏使用独立“主题”菜单
  切换全局主题，“更多操作”菜单中的“渲染模式”子菜单切换 Markdown 后端。
  菜单、编辑器、语法高亮和四种预览后端会同步刷新；“渲染模式”子菜单会勾选
  当前后端。
- 程序随应用打包 VS Code 与 Visual Studio 风格主题包，每套均包含深色、
  浅色和蓝色主题。
- 主题切换复用主项目的 `ThemeTransition`，以圆形扩散动画过渡，并在动画期间
  锁定重复选择。打开主题菜单时会提前缓存当前画面，选择主题后立即
  启动动画，不再等待切换瞬间同步截图。
- 各自视图的顶部工具栏提供四枚纯图标的分段式查看模式按钮，可切换编辑、预览、分屏和
  所见即所得四种互斥布局。当前模式以凸起的白色图标按钮和主题强调色显示。
  “实时预览”使用本地打包的 CodeMirror 6 和 `@lezer/markdown`，在编辑区
  直接渲染标题、强调、高亮、引用、列表、任务、链接、图片、脚注、公式与提示块。
- CodeMirror 按标签保存独立编辑状态、撤销历史和滚动位置；WebEngine 与
  C++ 之间使用带标签 ID 的防抖同步，切换标签时不会把内容写入错误文档。
  代码围栏和标题提供折叠栏；GFM 表格、行内/显示公式、Mermaid、代码块和
  独立图片使用原生或自定义 widget 直接渲染。代码块支持语法着色与复制，
  表格单元格显示常用行内格式，图片支持点击放大；光标进入对应块或行时会恢复
  Markdown 源码以继续编辑。编辑图片或表格时，源码显示在上方，当前渲染结果继续
  保留在下方实时预览。
- 所见即所得模式与源码、分屏模式共用宿主格式工具栏，按钮通过当前编辑器适配器
  投递到 `QPlainTextEdit` 或 CodeMirror；撤销/重做状态、选区、选中文本翻译、
  AI 文档处理、查找定位、图片粘贴/拖入和外链打开均已接通。网页内不再维护重复工具栏。
- 超过 50 万字符的文档从“所见即所得”请求切换时会自动回退到分屏模式，
  较大文档的 CodeMirror 到宿主文本同步也会使用更长节流间隔。
- 不显示独立菜单栏；文件与视图功能集中到顶部快捷行为栏的下拉
  按钮。新建可通过 `Ctrl+N` 或标题栏右上角“打开的标签”左侧的添加按钮使用，
  打开功能位于“文件”菜单，保存按钮位于顶部格式工具栏左侧。文本编辑继续使用
  系统标准快捷键。
- 主窗口使用 36px 高的自绘无边框标题栏，并在下方增加独立文档工具栏；保留
  拖动、双击最大化、边缘缩放和主题描边效果。
- 左侧活动栏下方与标题栏左上角不绘制分隔线；右侧“+”按钮与相邻标题栏
  行为按钮采用相同的 34×34 对齐尺寸。
- 左侧活动栏与标题栏使用相同的背景色，标题栏底边和活动栏顶边不绘制边框。
- 停靠窗与编辑区的分隔线使用 1px 细线，鼠标悬浮时以主题强调色高亮；
  普通分屏分隔线也使用相同的悬浮反馈。
- 底部状态栏左侧以左侧停靠窗开关开头；右侧连续提供打开的标签、反链、出链
  和大纲按钮，并以右侧停靠窗开关结尾。打开大纲后大纲停靠窗显示在主窗口右侧，
  并与“打开的标签”“润色”组成右侧标签组。
- 文档工具栏下方不再嵌套独立的 `appRoot` 空容器；源码、预览和插件视图直接占据
  工作区主体，富文本预览的顶部留白为零，正文紧贴文档工具栏。
- 应用图标使用 `Nebula::Icons` 中的 `ic_fluent_document_text`，以多尺寸
  `QIcon` 同时应用于运行时窗口，并通过 `resources/app.ico` 嵌入 Windows
  可执行文件。
- 顶部标题栏始终显示，不再提供隐藏入口，避免窗口关闭控件被一并隐藏。
- Qt、WebEngine 和 QML 预览使用统一的主题滚动条：透明轨道、细圆角滑块、
  无上下箭头，并跟随主题颜色和悬停状态变化。
- 主窗口最左侧提供 VS Code 风格活动栏，包含“知识库”“AI 对话”等入口；
  “知识库”和“AI 对话”共享左侧停靠区域并以标签页方式切换；大纲停靠窗
  独立位于右侧。每个停靠窗都可以关闭、显示和恢复位置。停靠窗标签栏会跟随当前主题配色，并与
  主窗口之间使用更明显的主题边框。
- 活动栏还提供 AI 对话入口：相邻面板显示“新对话”按钮和主程序的最近对话
  列表。点击新对话或历史记录才会创建或切换到 `NEBULA` AI 标签页；
  关闭后不会在下次启动时强制重新打开。历史项悬浮时右侧显示删除按钮。
- 活动栏提供“关系图谱”入口，点击后复用唯一的图谱标签页。`Nebula::RelationshipGraph`
  子模块递归扫描知识库中的 Markdown，解析 `[[Wiki 链接]]` 和相对 Markdown
  链接，默认显示当前笔记两跳范围内的关系。节点可独立拖动，连线实时跟随；
  画布可通过左键拖动空白区域或按住中键拖动；单击节点仅选中，双击或右键菜单
  才打开对应笔记。
- 关系图谱支持两种可切换视图：原生 Qt 图谱和默认的炫彩 Canvas 图谱。
  Canvas 视图由可选的 `relationship-graph-web` 插件按需加载，WebEngine
  页面和资源位于插件目录；插件缺失时自动回退原生 Qt 图谱。
- Markdown 支持知识库双链：`[[笔记]]`、`[[笔记|显示名]]`、`[[目录/笔记]]`
  和 `[[笔记#标题]]`。预览中的双链和编辑区中的 `Ctrl+单击` 都可直接跳转；
  目标不存在时可确认在当前知识库创建对应 Markdown 笔记。代码块和行内代码中的
  双链语法不会被解析。关系图会同时显示入链与出链，用于查看反向链接。
- 标准 Markdown 单链 `[显示名](相对路径.md)` 同样可以在预览中直接点击，或
  在源码与实时编辑模式中 `Ctrl+单击`。目标会作为新标签打开；已经打开时则
  切换到现有标签。支持相对路径、URL 编码和 `#标题` 锚点。
- 活动栏提供“扩展中心”入口，点击后复用唯一的“扩展中心”标签页。该页面统一管理
  Skills 和本地 stdio MCP Server；内置 Skill 只读，用户导入的 Skill 可以启用、
  停用和移除，启用状态会持久化并在下一次 AI 请求时注入系统提示词。
- MCP 页面支持添加、编辑、启停和移除 Server，连接后通过 `tools/list` 展示工具，
  并可手动输入 JSON 参数调用 `tools/call`。Server 只会在用户确认后启动；
  已连接工具可由 AI 在对话中请求，并按“每次询问 / 始终允许 / 始终拒绝”
  的持久化工具策略执行。
- Skill 采用 UI 无关的 `Nebula::SkillRuntime` 子模块，只依赖 Qt Core。初始 Skill
  是纯数据包，至少包含 `manifest.json` 与 `SKILL.md`，不会执行脚本。来源优先级为
  工作区 `.nebula/skills`、用户应用数据目录、内置资源目录；同一 ID 由高优先级
  来源覆盖。
- Skill 可携带 `references/`、`assets/` 和 `scripts/` 资源。references 会按需
  通过只读 `nebula_skill_read` 工具加载，文档任务则在字符预算内自动补充；
  脚本仅作为静态文件保存，不会执行。
- “Skill 市场”页读取静态 JSON 索引，展示版本、发布者、权限和 SHA-256，并可下载
  安装到同一用户 Skill 目录。市场不拥有独立安装逻辑，也不绕过 Skill Runtime 的
  路径、大小和包结构校验。
- “插件市场”支持安装沙箱 Web 插件，并在中心标签页直接打开。插件只能访问自身
  目录和清单声明的宿主能力；内置 `Nebula Canvas` 可用于验证绘图、导出和插入
  Markdown 流程。协议见 [Nebula Web 扩展](../../docs/EXTENSIONS.md)。
- 应用同时携带基于官方 `@excalidraw/excalidraw 0.18.1` 的 Excalidraw 官方适配
  插件，支持打开和保存场景、自动恢复、导出 PNG 以及插入 Markdown。字体和动态
  资源均离线打包，不依赖 CDN。
- 官方 Office Preview 插件支持离线只读打开 `.docx`、`.xlsx` 和 `.csv`。Office
  文件通过分块只读通道传给 WebEngine 沙箱，不执行宏，也不会写回原文件。
- 扩展中心同时提供 Mermaid Studio、Markdown 表格编辑器、Markmap 思维导图和
  Markdown 看板。“更多操作 → 插件工具”可直接打开这些官方插件。
- 插件菜单会依据当前文档内容显示：只有存在表格时才出现表格编辑，存在标题时
  才出现思维导图，存在任务时才出现看板。表格编辑器会定位到光标所在表格；
  WebEngine 预览中双击表格也可直接打开对应表格。
- SQLite Viewer 支持离线浏览 `.sqlite/.sqlite3/.db` 数据库、表、视图和只读
  SQL 查询，结果可导出 CSV 或插入 Markdown 表格。
- Marp Slides 可以把当前 Markdown 渲染为分页幻灯片并导出独立 HTML；图片
  标注插件支持矩形、箭头、画笔和文字，并能把压缩结果插入 Markdown。
- Calendar & Daily Notes 提供月历、每日笔记存储和当前日记插入；Structured
  Data Editor 支持 JSON、YAML、TOML 树形编辑、代码块定位和哈希保护替换。
- Data Explorer 支持 CSV、TSV、XLSX、JSON/JSONL 的搜索、排序、数值统计、
  分组汇总、图表生成以及 CSV、Markdown、SVG、PNG 导出。
- Git Document History 通过宿主的参数白名单只读桥接查看当前文件历史、提交
  差异和未提交改动。历史版本只会另存为新文件，不提供覆盖、commit、push、
  reset 或 clean 等写操作。
- 插件 API 支持专用数据目录、SHA-256 守卫的选区替换、自定义文件类型、命令和
  菜单位置；不再要求插件用 `localStorage` 保存编辑状态。
- 用户安装的 Skill 在市场中存在更高版本时可显式更新。更新保留启用状态，
  通过同目录备份和失败回滚替换文件，不会覆盖内置或工作区来源。
- 内置“Markdown 写作润色” Skill 支持润色选区或提出修改建议；“技术文档审阅”
  支持对选区或整篇文档生成审阅结果。
- 状态栏最左侧提供设置按钮。点击后打开独立的编辑器设置窗口，采用左侧分类导航、
  搜索框和右侧分组卡片布局。设置窗口统一提供外观与主题、编辑器、AI 模型连接、
  AI 对话、扩展与插件、更新与版本、关于等入口；主题切换、扩展管理、检查更新、
  下载安装以及版本回退都不再需要从主界面多个按钮分别进入。
- 状态栏提示使用位于主题按钮右侧的独立 `QLabel`，支持定时清除并按可用空间收缩；
  提示内容不会再覆盖设置、主题或其他左侧状态按钮。
- 外观与背景页提供“界面语言”选择，支持跟随系统、简体中文和 English。
  选择会持久化到共享设置，重新启动后加载对应的 Qt 翻译资源。
- 设置内容与主程序共用 `QSettings("Nebula", "Nebula Chat")` 中的连接、模型、
  对话参数和 Markdown 渲染配置；设置窗口不再提供保存/取消按钮，语言、连接、
  对话参数、渲染后端和主题选择都会在修改后即时保存并生效。
- 设置的外观页使用系统已安装字体选择界面字体和等宽字体，不随程序打包字体，
  避免额外增加可执行文件体积。
- `NEBULA` 标签页与其他 Markdown 标签使用不同类型的模型数据；上方继续
  使用源码栏和预览栏展示完整对话转录，下方使用主程序风格的输入框。
  用户消息和流式 AI 回复会以 Markdown 形式追加到源码栏并实时预览。
- AI 会话读取主程序同一份 `conversations.json`，Provider、模型和接口配置
  也默认复用主程序设置。
- 知识库使用文件系统层级组织：知识库对应根目录，文件夹对应子目录，
  Markdown 文件对应笔记；点击笔记会在编辑区打开或切换到对应标签。
- 知识库停靠窗顶部提供新建知识库、从文件夹添加、新建文件夹、新建笔记和
  刷新五个纯图标按钮，并在右侧提供全部折叠和全部展开；这些操作不再重复
  出现在左侧活动栏。
- 知识库树支持节点右键菜单：知识库和文件夹提供新建操作与资源管理器入口，
  Markdown 笔记提供打开和在资源管理器中显示操作；所有节点都支持重命名和
  删除。删除知识库只会从列表中移除，文件夹和笔记的删除会先确认并执行真实
  文件系统操作。
- 知识库文件夹支持批量导入支持的文档，以及递归导入整个文件夹及其内容；
  同名项目自动生成带序号的新名称，不覆盖已有文件。树的展开状态会持久化，
  单击文件夹只选中，双击或单击分支指示器才展开或收起。
- 支持新建知识库、从现有文件夹添加知识库、新建文件夹和新建 Markdown、
  HTML、Text、JSON 或 XML 笔记；知识库列表保存在应用数据目录的
  `notebooks.json` 中。
- 大纲页按标题级别生成树结构；点击节点或使用键盘切换当前节点时，源码栏
  和当前预览后端会同时跳转到对应标题。ATX 和 Setext 标题均可识别，围栏
  代码块中的 `#` 不会误生成节点。存在同级分支时使用主题感知的虚线连接；
  WebEngine 预览滚动时，大纲会自动高亮当前章节且不会反向触发跳转。

## 文档类型

“新建”和“新建笔记”会先选择文档类型，并据此决定文件扩展名、源码高亮和
预览链路：

| 类型 | 扩展名 | 源码区 | 预览 |
| --- | --- | --- | --- |
| Markdown | `.md`、`.markdown`、`.mdown` | Markdown 分层高亮与格式工具栏 | Qt、md4c、WebEngine 或 QML 增强 |
| HTML | `.html`、`.htm` | HTML 标签、属性、CSS、脚本高亮 | WebEngine 直接加载原始 HTML 文档，支持脚本交互和页面导航 |
| 纯文本 | `.txt`、`.text` | 无语法高亮，不解释任何标记 | WebEngine 中经过 HTML 转义的 `<pre>` 原文 |
| JSON | `.json` | 键、字符串、数字、字面量和标点分层高亮 | 格式化、语法校验和 highlight.js 代码预览 |
| XML | `.xml` | 标签、属性、注释、CDATA、实体和声明高亮 | 格式化、语法校验和 highlight.js 代码预览 |
| PDF | `.pdf` | 无源码区，只读文档 | WebEngine 内置 PDF 查看器，复用地址栏、前进、后退和刷新 |
| 图片 | `.png`、`.jpg`、`.jpeg`、`.gif`、`.webp`、`.bmp`、`.svg` | 无源码区，只读文档 | QML 图片查看器，支持适应窗口、1:1、缩放、拖动和旋转 |
| 视频 | `.mp4`、`.m4v`、`.mov`、`.webm`、`.avi`、`.mkv`、`.wmv` | 无源码区，只读文档 | Qt Multimedia QML 播放器，支持进度、音量、倍速、循环和全屏 |

打开文件、拖入文件、会话恢复和标签页图标都会根据扩展名恢复对应类型。
HTML 笔记以文件所在目录作为 WebEngine 的 base URL，因此相对图片、样式和
脚本可以随文档加载。页面内按钮、脚本状态更新、锚点和同目录 HTML 页面跳转
均可使用。HTML 预览顶部提供地址栏、后退、前进、刷新和“源码”按钮；
HTTP/HTTPS 页面会在 WebEngine 预览内直接打开，按 `Alt+Left` 或
`Alt+Right` 可在浏览历史中前后移动。Markdown 预览保持更严格的安全策略，
其中的外部链接仍交给系统浏览器打开。

PDF 仅作为只读文档打开，不出现在“新建”或“新建笔记”的类型列表中。打开后
源码栏会隐藏，预览区占满工作区；PDF 页面由 WebEngine 内置查看器渲染，顶部
继续复用 HTML 浏览器的地址栏、前进、后退和刷新操作。PDF 标签保存文件路径，
但不会把二进制内容读入源码编辑器或写入会话文件。

图片同样作为只读文档打开。QML 图片查看器会显示文件尺寸和当前缩放比例，
支持滚轮缩放、拖动平移、双击切换适应窗口/原始大小、90 度旋转以及透明背景
棋盘格。GIF 使用 `AnimatedImage` 播放；图片标签只保存路径，不把图片内容写入
会话文件。图片不会出现在“新建笔记”类型列表中。

JSON 和 XML 是可编辑笔记类型，可在“新建笔记”中直接创建。右侧预览会先
校验语法并格式化有效文档，再复用 WebEngine highlight.js 显示语言标签、行号
、复制按钮和代码块折叠按钮。标签、属性、字符串、数字、字面量和注释使用
不同色系；折叠后工具栏会显示代码行数，并可随时展开。语法错误时会显示具体
行列和错误原因，同时继续展示并可编辑原始源码，不会阻止保存。

JSON 和 XML 代码行号右侧提供独立的代码段折叠栏，分别按括号、元素和缩进
层级识别可折叠范围。折叠控件不属于代码文本，因此选择源码或点击“复制”时
不会包含折叠箭头和行数摘要。

视频文件同样作为只读文档打开。播放器使用 Qt Multimedia 和 Windows Media
Foundation，而不是当前未启用 H.264/AAC 的 WebEngine。支持播放/暂停、进度
跳转、时间显示、音量与静音、0.5x 至 2x 倍速、循环和应用窗口全屏。切换到
其他标签时会自动暂停，避免后台继续播放声音。实际可播放的编码取决于 Windows
中的媒体编解码器；H.264/AAC MP4 通常在 Windows 提供 Media Foundation 支持时
可直接播放，H.265 或 AV1 可能需要额外系统扩展。

## WebEngine 增强语法

代码围栏可以在语言后声明需要高亮的行，所有代码行默认显示行号：

````markdown
```cpp {2-3}
int first = 1;
int second = 2;
int third = first + second;
```
````

围栏代码块标记为 `mermaid` 时会渲染为图表；图表跟随当前主题配色，解析失败
时会保留原始源码。图表右上角提供缩小、恢复、放大和 SVG 导出按钮：

````markdown
```mermaid
flowchart LR
    Markdown --> md4c
    md4c --> WebEngine
```
````

支持 `NOTE`、`TIP`、`IMPORTANT`、`WARNING` 和 `CAUTION` 五种提示块：

```markdown
> [!NOTE]
> 这里是一段需要强调的说明。
```

普通围栏代码块会显示语言标签和复制按钮；代码块和表格沿用正文的默认块级
宽度，不做单独限宽。全屏或仅预览布局下，WebEngine 预览正文最大宽度调整为
900px 并居中，顶部保留 24px、左右保留 40px 留白。点击本地图片可以在页面内放大查看，按 `Esc`、关闭按钮或点击
遮罩即可退出。

### 大文件与实时预览

编辑预览采用可见性和文件规模两条控制线：

- 源码编辑模式或预览栏隐藏时，不再在后台重新解析整篇文档。
- 小文件停止输入约 120ms 后刷新，中型文件调整为约 450ms。
- 超过约 50 万字符的文件会先挂载首段文本，再按约 10ms 的时间片继续插入；
  加载期间窗口和首段预览保持可响应，编辑器暂时只读，状态栏显示非阻塞进度。
- 大文件不会创建全文 Markdown 语法高亮器，避免打开或切换标签时对全部行
  执行 `rehighlight()`。
- 超过约 128KB 的 WebEngine 预览进入快速模式：不再在首屏加载 highlight.js、
  KaTeX 和 Mermaid，也不创建代码行号或工具栏；先显示约 64KB 的章节，
  其余章节按约 16ms 的间隔逐渐追加。
- 快速预览按 Markdown 标题划分稳定章节；编辑时只重新解析发生变化的章节，
  不再从首个章节重新执行整篇快速渲染。
- 可见区域附近的代码块会在首屏完成后懒加载 highlight.js 并着色；公式块使用
  同样的可见区域策略懒加载 KaTeX。代码行号、Mermaid 和部分富交互仍只在
  普通小文件的完整模式中启用。
- 大纲跳转到尚未追加的章节时会推动渐进加载继续，直到目标标题进入 DOM。
- 超过约 150 万字符时仍立即显示首个预览章节，但不会自动追加其余章节；
  滚动到当前预览底部时再加载后续章节，按 `F5` 可以重新刷新首屏。
- 普通 WebEngine 预览的页面壳、脚本和主题样式只加载一次；后续编辑通过
  页面内内容替换更新，不再为每次输入重载 Chromium 页面。
- 标题目录在停止输入后单独低频刷新，不再阻塞每次预览。
- 会话只持久化未命名或未保存标签的正文；未修改的磁盘文件在恢复时重新读取，
  避免会话文件随大文件持续膨胀。

这种策略优先保证编辑输入不被整篇重排卡住。超大文件仍建议按章节拆分；如果
需要在单文件中持续查看完整预览，应进一步采用分块虚拟化渲染。

任务列表可以直接在预览中勾选，修改会回写当前 Markdown 源码：

```markdown
- [ ] 待办事项
- [x] 已完成事项
```

脚注使用标准 GFM 语法，支持引用跳转和返回：

```markdown
正文中的脚注引用[^note]。

[^note]: 脚注内容。
```

图片使用 `alt` 或 Markdown 标题生成图注，标题还可以附带尺寸。支持
`图注|宽x高`、`width=宽;height=高` 和纯 `宽x高` 三种写法：

```markdown
![示例图注](image.png "示例图注|320x180")
```

## 模块边界

`Nebula::MarkdownCore` 是无 UI 依赖的解析模块，输入 Markdown，输出适合
`QTextDocument` 使用的安全 HTML。它只依赖 Qt Core、Qt Gui 和模块内附带的
md4c。图片默认策略仍是移除；应用通过
`MarkdownRenderer::RenderOptions::ImagePolicy::AllowLocalFiles` 显式开启
本地图片。

`Nebula::MarkdownRuntime` 在此基础上优先加载可选的 Markdown HTML 插件；
插件不存在时自动回退到内置 md4c。因此普通项目只链接
`Nebula::MarkdownRuntime` 即可获得稳定的最低可用能力。

应用中的 `QPlainTextEdit`、`QTextBrowser`、语法高亮和主题 CSS 属于显示适配
层，不是 Markdown 核心的一部分。其他项目可以替换成自己的 Widget、QML 或
WebEngine 显示层，同时继续复用同一套解析入口。

主窗口按职责拆分为多个实现单元：`MarkdownEditorWindow.cpp` 负责窗口装配和
文档编辑主流程，`MarkdownEditorWindow.EditorWorkspace.cpp` 负责预览渲染、
大纲、滚动同步和实时编辑器，`MarkdownEditorWindow.Documents.cpp` 负责新建、
打开、大文件分帧载入、链接跳转、保存与导出，
`MarkdownEditorWindow.Window.cpp` 负责窗口生命周期、键盘、拖放与停靠窗交互，
`MarkdownEditorWindow.Workspace.cpp` 负责知识库、设置、关系图谱和 AI 工作页。
可复用的主题、文稿和拖入文件过滤逻辑分别位于
`ui/EditorThemeStyle`、`preview/PreviewThemeStyle` 和
`ai/AiTranscriptBuilder`、`document/DocumentDropTarget`；关系图谱 Web 视图仍由独立的
`relationship-graph-web` 插件承载。

## 在仓库中构建

应用包含四种显示后端和完整主题系统，因此除了 Widgets 外还需要 Qt
WebEngineWidgets、Multimedia、QML、Quick、QuickControls2、QuickWidgets、Network、Sql
和 Svg 组件。

```powershell
cmake -S . -B build
cmake --build build --config Debug --target nebula_markdown_editor
.\build\apps\markdown_editor\Debug\nebula_markdown_editor.exe
```

可以构建不链接 WebEngine、QML、Quick 和 Multimedia 的 lite 版本：

```powershell
cmake -S . -B build-lite `
  -DNEBULA_MARKDOWN_EDITOR_LITE_PREVIEW=ON
cmake --build build-lite --config Release `
  --target nebula_markdown_editor
.\build-lite\apps\markdown_editor\Release\nebula_markdown_editor.exe
```

lite 版本使用 md4c + Qt 作为 Markdown 预览，保留基础 HTML/文本显示、
编辑、标签页、知识库、AI、HTML 和 SVG 导出；PDF 导出、PDF 查看、
视频播放、CodeMirror 实时编辑以及 WebEngine/QML 关系图谱视图需要完整版。

默认完整版不会在主程序中直接链接 QtWebEngine。WebEngine Markdown 预览、
CodeMirror Live Editor 和 HTML/PDF 导出统一由可选的
`webengine-suite` 插件提供，首次使用相关功能时才加载：

```text
plugins/webengine_suite/
    nebula_webengine_suite_plugin.dll
    plugin.json
```

插件缺失或被 `NEBULA_DISABLE_WEBENGINE_SUITE_PLUGIN=1` 禁用时，Markdown
预览回退到 Qt，HTML 导出使用内置轻量实现，PDF 和 Live Editor 会提示需要插件。
可以通过 `NEBULA_WEBENGINE_SUITE_PLUGIN_PATH` 或
`NEBULA_WEBENGINE_SUITE_PLUGIN_DIR` 覆盖插件位置。

也可以直接指定主题或启动布局：

```powershell
.\build\apps\markdown_editor\Debug\nebula_markdown_editor.exe `
  --theme nebula-light

.\build\apps\markdown_editor\Debug\nebula_markdown_editor.exe `
  --hide-source

.\build\apps\markdown_editor\Debug\nebula_markdown_editor.exe `
  --theme nebula-dark --switch-theme nebula-light

.\build\apps\markdown_editor\Debug\nebula_markdown_editor.exe `
  --open-ai-extensions

.\build\apps\markdown_editor\Debug\nebula_markdown_editor.exe `
  --open-ai-extensions --open-skill-market
```

启动阶段默认先显示窗口，再异步初始化 AI 会话、知识库、Skills 和 MCP；
知识库文件树在工作线程扫描后再回到主线程更新界面。WebEngine 预览与开发者
工具也在首次使用时才创建。需要诊断启动耗时时可运行：

启动画面使用新版透明立方体图标和 720×420 深色圆角卡片，带有金色环境光、
蓝紫边缘光、轨道光环、柔和投影与进度亮带，并随中英文界面切换文案。需要
单独检查启动画面渲染时，可传入 `--write-splash-pixmap <png-path>`。

```powershell
.\build\apps\markdown_editor\Release\nebula_markdown_editor.exe `
  --startup-trace
```

追踪默认写入系统临时目录的 `nebula-markdown-startup-trace.log`，也可以通过
环境变量 `NEBULA_STARTUP_TRACE_FILE` 指定路径。

布局快捷键：

- `Ctrl+Alt+S`：编辑模式
- `Ctrl+Alt+P`：预览模式
- `Ctrl+滚轮`：在源码编辑区或 QML 增强预览中放大、缩小
- `Ctrl+Alt+L`：分屏模式
- `Ctrl+Alt+W`：CodeMirror 所见即所得
- `Ctrl+Shift+O`：显示或隐藏左侧导航
- `Ctrl+N`：新建 Markdown 标签页
- `Ctrl+W`：关闭当前标签页
- `Ctrl+Alt+K`：插入知识库双链
- `Ctrl+Alt+N`：在当前知识库目录新建 Markdown 笔记
- `Ctrl+单击`：打开编辑区中的知识库双链
- `F5`：立即刷新预览

仓库构建会同时编译 `nebula_markdown_md4c_plugin`，并把它复制到应用的
`plugins/renderers/markdown/md4c` 目录。状态栏会显示当前使用的渲染后端。

## 独立源码构建

应用也可以作为独立工程构建，只需要保留仓库中的 `modules` 目录：

```powershell
cmake -S apps/markdown_editor -B build/markdown-editor `
  -DCMAKE_PREFIX_PATH="C:/Qt/Qt5.15.2/5.15.2/msvc2019_64"
cmake --build build/markdown-editor --config Debug
```

## 消费安装后的模块

先安装 `NebulaSDK` 组件，再通过 `find_package` 构建：

```powershell
cmake --install build --config Debug `
  --component NebulaSDK `
  --prefix build/module-sdk

cmake -S apps/markdown_editor -B build/markdown-editor-installed `
  -DNEBULA_USE_INSTALLED_PACKAGES=ON `
  -DCMAKE_PREFIX_PATH="C:/Qt/Qt5.15.2/5.15.2/msvc2019_64;build/module-sdk"
cmake --build build/markdown-editor-installed --config Debug
```

如果项目只需要解析能力，也可以直接把 `Nebula::MarkdownCore` 链接到非 GUI
应用，并调用：

```cpp
#include <nebula/markdown/MarkdownRenderer.h>

const QString safeHtml = MarkdownRenderer::toHtml(markdown);
```

## 安全说明

Markdown 核心默认禁用原始 HTML，并移除 Markdown 图片，避免聊天内容触发
本地文件或远程资源请求。这个默认行为没有改变。

编辑器场景明确选择 `AllowLocalFiles` 后，仅保留真实存在、扩展名受支持的
本地图片文件；HTTP/HTTPS、data URL、缺失文件和非图片文件仍会被移除。
WebEngine 预览使用 CSP 仅允许随程序打包的本地增强脚本、样式、字体和
本地图片，禁止加载网络资源；预览只允许点击 HTTP/HTTPS 链接，页面本身
不会导航到其他地址。Mermaid 以 `securityLevel: "strict"` 渲染，并保留
图表源码作为解析失败时的回退内容。

Skill 导入当前只接受本地目录，拒绝符号链接、越界路径、超过 10 MB 或
500 个文件的包。MCP Server 不会随程序启动自动运行，只能在用户确认后启动；
工具可以由用户手动调用，也可由模型请求；默认每次模型调用都需要宿主确认，
“始终允许”是用户显式配置的例外策略。
MCP 配置、环境变量和工具授权策略以明文保存，HTTP/SSE MCP 尚未启用。Skill 权限字段当前用于展示和
后续授权模型，不会绕过编辑器的既有文件访问与网络边界。
