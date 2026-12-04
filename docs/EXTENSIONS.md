# Nebula Web 扩展

Nebula 第一版第三方插件系统面向沙箱 Web 扩展。插件可以增加绘图、白板、
图形编辑、数据展示等独立标签页，但不能直接加载 DLL/SO，也不能访问编辑器
内部的 Qt 对象。

入口位于左侧活动栏的扩展按钮。其中的“插件市场”负责加载市场索引、下载安装、
更新、打开和移除插件。Skill 和 Web 插件是两种不同的包，不能在市场间混用。

## 扩展清单

扩展目录必须包含 `manifest.json`，默认入口为 `index.html`：

```json
{
  "schemaVersion": 1,
  "apiVersion": 1,
  "id": "example-canvas",
  "name": "Example Canvas",
  "version": "1.0.0",
  "description": "A sandboxed canvas editor.",
  "publisher": "Example",
  "entry": "index.html",
  "icon": "icon.svg",
  "permissions": [
    "clipboard.write",
    "file.save",
    "document.insertMarkdown"
  ],
  "categories": ["绘图"]
}
```

扩展 ID 只能使用小写字母、数字、点、下划线和连字符。入口和图标必须位于
扩展目录内，不能使用绝对路径、盘符或 `..` 越界。

扩展文档通过专用 `nebula-extension://` 协议提供给 WebEngine。宿主按文件类型
返回正确的 MIME，从而支持现代 ES Module、Web Worker、WASM 和字体资源。

## 宿主机能力

插件页面加载后可以连接 `QWebChannel` 对象 `nebula`：

```javascript
window.nebula.copyText(text);
window.nebula.saveFile(
  "drawing.svg",
  "image/svg+xml",
  base64Data);
window.nebula.insertMarkdown("![绘图](data:image/svg+xml;base64,...)");
window.nebula.setTitle("新标题");
```

能力必须在 `permissions` 中声明：

- `clipboard.write`：写入剪贴板。
- `file.save`：由用户选择路径后保存文件。
- `document.insertMarkdown`：把内容插入打开插件时关联的 Markdown 标签页。
- `git.read`：通过宿主的固定参数白名单读取当前文档 Git 历史与差异。

`setTitle` 不需要权限，只修改插件标签页标题。宿主会拒绝未声明的能力。

### 插件数据存储

声明 `plugin.storage` 后，插件可以使用专用数据目录，而不依赖 WebEngine
`localStorage`：

```javascript
window.nebula.writeStorage(
  "board.json",
  base64Utf8(JSON.stringify(board)));

window.nebula.storageChanged.connect((name, success, error) => {});
window.nebula.readStorage("request-1", "board.json");
window.nebula.storageReadFinished.connect(
  (requestId, base64Data, error) => {});
window.nebula.removeStorage("board.json");
```

文件名只能是数据目录中的单层文件名，单文件最大 8 MB。不同插件使用不同的
数据目录。

### 安全写回选区

声明 `document.replace` 后，插件可以替换经过完整性校验的原选区：

```javascript
const hash = await sha256(originalText);
window.nebula.replaceDocumentRange(
  start,
  end,
  hash,
  replacementMarkdown);
```

`hash` 是原文本 UTF-8 数据的 SHA-256。宿主会重新计算当前选区哈希；如果文档
已经变化，替换会被拒绝。插件不能绕过该检查直接写文件。

### 贡献点

扩展清单可以声明自定义文件类型、命令和菜单位置：

```json
{
  "permissions": [
    "plugin.storage",
    "document.replace"
  ],
  "contributes": {
    "fileTypes": [
      { "extension": "mmd", "name": "Mermaid 图表" }
    ],
    "commands": [
      { "id": "open-mermaid", "label": "打开 Mermaid Studio" }
    ],
    "menus": [
      { "location": "more-options", "command": "open-mermaid" }
    ]
  }
}
```

当前支持 `more-options` 菜单位置。文件类型会加入打开和拖放过滤器；打开注册
类型时，Nebula 会创建“插件文档”标签页，并把文件作为只读文档传给对应插件。

命令还可以通过 `contexts` 和 `availability` 限定出现条件。例如：

```json
{
  "id": "edit-current-table",
  "label": "编辑当前 Markdown 表格",
  "contexts": ["markdown"],
  "availability": "markdown-table"
}
```

当前支持的能力检测：

- `markdown-table`：文档中存在 Markdown 表格。
- `mermaid-block`：文档中存在 Mermaid 围栏。
- `markdown-headings`：文档中存在标题。
- `markdown-tasks`：文档中存在任务列表。

菜单只会显示适用于当前标签页和当前文档内容的插件命令。传给插件的上下文还
包括当前光标位置和选区范围；表格编辑器会优先选择光标或选区所在的表格。
在 WebEngine 预览中双击表格，会直接打开 Markdown Table Editor 并定位到该表格。

## 安全边界

- 插件 HTML 在独立 `QWebEngineView` 中运行。
- 禁止插件打开新窗口、访问远程 URL、使用浏览器权限或执行外部导航。
- 插件只能加载自身目录、`qrc`、`data` 和 `blob` 内容。
- 文件保存必须经过系统文件选择器。
- 插件包有文件数量、单文件路径和总大小限制。
- 市场包在安装前必须通过 SHA-256 和可选大小校验。
- 安装使用临时目录和原子替换；更新失败会恢复旧版本。
- 用户文档、设置和插件数据不属于扩展安装目录，移除插件时不会删除插件数据。

Qt 6 会为每个插件建立独立持久化 WebEngine Profile。Qt 5.15 因运行期限制
使用默认 Profile，插件目录与导航边界仍然独立。

## 市场索引

市场索引是 JavaScript Object Notation（JSON）文件，支持 HTTPS。
普通 HTTP 只允许 localhost，也支持本地文件和 qrc，便于开发和使用内置示例。

```json
{
  "schemaVersion": 1,
  "name": "Example Extension Market",
  "extensions": [
    {
      "id": "example-canvas",
      "name": "Example Canvas",
      "version": "1.0.0",
      "description": "Interactive canvas editor",
      "publisher": "Example",
      "downloadUrl": "packages/example-canvas.extension.json",
      "sha256": "64-character-lowercase-sha256",
      "size": 12345,
      "permissions": ["file.save"],
      "categories": ["绘图"]
    }
  ]
}
```

下载地址可以使用相对市场索引的路径。远程市场必须使用 HTTPS，且下载地址也
必须使用 HTTPS。

## 包格式

扩展包是可审计的 JSON 文件，所有文件内容使用 Base64：

```json
{
  "schemaVersion": 1,
  "files": {
    "manifest.json": "eyJzY2hlbWFWZXJzaW9uIjoxLC...",
    "index.html": "PCFkb2N0eXBlIGh0bWw+..."
  }
}
```

仓库提供打包脚本：

```powershell
.\scripts\package-extension.ps1 `
  -ExtensionDirectory .\extensions\example-canvas `
  -OutputPath .\market\packages\example-canvas.extension.json
```

脚本拒绝符号链接，并输出市场索引需要的 SHA-256 和大小。

## 内置示例

`Nebula Canvas` 是随应用打包的验证插件，位于：

`apps/markdown_editor/resources/extensions/nebula-canvas`

它使用纯 HTML/CSS/JavaScript 绘制路径，支持复制 SVG、保存 SVG，以及向关联
Markdown 标签页插入 SVG 图片。

## 官方 Excalidraw 适配

应用同时携带基于官方 `@excalidraw/excalidraw 0.18.1` 的适配插件，源码位于：

`plugins/extensions/nebula-excalidraw`

适配插件使用 React 挂载官方 Excalidraw 组件，并支持：

- 打开本地 `.excalidraw` 场景。
- 将编辑状态自动保存在插件本地存储中。
- 通过 Nebula 文件对话框保存 `.excalidraw`。
- 导出 PNG。
- 复制 PNG Data URL。
- 将当前画布作为 SVG 图片插入关联 Markdown。

官方字体和动态 Mermaid 模块都随插件离线打包。Excalidraw 包内部的
`esm.sh` 字体回退请求会被 WebEngine 请求拦截器重定向到插件自身的本地字体；
其他来自插件页面的 HTTP/HTTPS 请求会被阻止，因此运行时不依赖 CDN。

构建并更新本地插件：

```powershell
cd plugins/extensions/nebula-excalidraw
npm ci
npm run build
```

CMake 构建编辑器时会把 `dist/` 复制到：

`<应用目录>/extensions/official/nebula-excalidraw`

官方包的 MIT 许可证和第三方声明随插件一同复制。

## 官方 Office Preview 适配

应用还携带官方 Office Preview 只读插件，源码位于：

`plugins/extensions/nebula-office`

当前支持：

- Word `.docx`：使用 `docx-preview` 渲染为只读 HTML。
- Excel `.xlsx`：使用 `read-excel-file` 解析工作表，并显示为只读表格。
- CSV：使用插件内置的 RFC 4180 风格解析器显示。

从知识库、文件对话框或拖放打开 `.docx/.xlsx/.csv` 时，Nebula 会创建
`OfficeDocument` 标签页并自动加载 Office Preview。文档内容通过 WebChannel
以 1 MB 分块只读传输，不暴露原始文件路径，也不允许插件写回文件。

Office Preview 的文件限制：

- 单个文档最大 48 MB。
- 表格最多显示 10,000 行和 500 列，按批次加载。
- 宏、外部链接、链接对象和嵌入脚本不会执行。
- Word 的复杂浮动对象、修订和公式，以及 Excel 的图表、透视表和高级格式
  可能无法完整呈现。
- 当前为只读预览；需要编辑时请使用系统 Office、WPS 或其他外部应用。

构建命令：

```powershell
cd plugins/extensions/nebula-office
npm ci
npm run build
```

生成的最小 DOCX/XLSX 回归样例位于 `tests/fixtures/office/`。

## Markdown 工具插件

以下官方插件随应用打包：

- `nebula-mermaid`：Mermaid Studio，支持实时预览、导出 SVG、复制、插入和
  哈希校验替换原 Mermaid 围栏，也支持打开 `.mmd` 文件。
- `nebula-table`：Markdown 表格编辑器，支持增删行列、对齐切换、源码导入和
  安全替换原表格；在编辑区按光标选择表格，或在预览中双击表格直接打开。
- `nebula-markmap`：把 Markdown 标题转换为可缩放、可折叠思维导图。
- `nebula-kanban`：把 Markdown 任务列表转换为可拖拽看板。
- `nebula-marp`：把当前 Markdown 渲染为 Marp 幻灯片并导出 HTML。
- `nebula-image`：对当前图片添加矩形、箭头、画笔和文字，导出或插入 Markdown。
- `nebula-calendar`：月历、每日笔记和日记 Markdown 插入。
- `nebula-structured`：JSON、YAML、TOML 图形化编辑和安全替换。
- `nebula-data-explorer`：CSV、TSV、XLSX、JSON 数据分析和图表导出。
- `nebula-git`：当前文档只读 Git 历史、差异和历史版本另存。

这些插件都通过 `plugin.storage` 保存草稿；Mermaid 和表格编辑器使用
`document.replace` 安全写回。命令会根据当前文档内容出现在中心工具栏
“更多操作 → 插件工具”中。

## Git 只读桥接

Web 插件不能直接启动 Git。Git Document History 声明 `git.read` 权限后，
通过宿主的固定操作接口读取当前已保存文档：

```javascript
window.nebula.requestGitOperation(
  "request-1",
  "history",
  JSON.stringify({ limit: 100 }));
window.nebula.gitOperationFinished.connect(
  (requestId, resultJson, error) => {});
```

当前只开放 `history`、`diff`、`version` 和 `working-diff`。宿主使用
`QProcess` 直接启动 `git`，禁用 shell 和任意参数，提交 ID 必须是 7 至 64 位
十六进制，文件路径由当前文档反推且必须位于仓库工作区内。插件不能执行
commit、push、reset、clean 或直接覆盖当前文件；历史版本通过 `file.save`
另存为新文件。

构建方式与 Office/Excalidraw 插件相同：

```powershell
cd plugins/extensions/nebula-mermaid
npm ci
npm run build
```

## SQLite Viewer

官方 SQLite Viewer 插件支持：

- 打开 `.sqlite`、`.sqlite3` 和 `.db` 文件。
- 浏览用户表和视图，支持分页。
- 执行只允许读取的 `SELECT`、`WITH`、`PRAGMA` 和 `EXPLAIN` 查询。
- 将结果复制或插入为 Markdown 表格。
- 将查询结果导出为 CSV。
- 通过 `plugin.storage` 保存最近一次查询。

数据库通过宿主文档分块接口加载到 `sql.js` 的内存副本。Viewer 在 SQL 层面
拒绝 INSERT、UPDATE、DELETE、DDL、ATTACH 等写操作，也不会把内存数据库写回
原始文件。为兼容 Qt 5.15 WebEngine，插件使用 `sql.js` 的 asm.js 运行版本，
代价是大型数据库查询速度低于 WASM 版本。

SQLite 插件源码位于 `plugins/extensions/nebula-sqlite`，测试数据库位于
`tests/fixtures/office/sample.sqlite`。

## 当前边界

第一版不支持直接安装 Obsidian 或 VS Code 插件。Obsidian 插件依赖 Obsidian
的 DOM、Vault、Workspace 和 CodeMirror API；VS Code 扩展依赖 Node.js 扩展
宿主和 `vscode` API。后续可以在当前权限和进程边界之上增加有限的兼容适配层。
