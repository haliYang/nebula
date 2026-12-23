# Nebula::DocxExport

`Nebula::DocxExport` 把编辑器内存中的 Markdown 文本转换为 Word `.docx`。
它不依赖主窗口或 WebEngine，也不会把 CPython 链接进 GUI 进程。

## 结构

```text
DocxExporter（Qt Core）
    │ JSON 请求、超时、取消
    ▼
nebula_docx_worker（独立进程）
    │ pybind11 嵌入 CPython
    ▼
nebula_docx.converter（Python）
    ├─ markdown-it-py
    ├─ python-docx
    └─ Pillow
```

C++ 调用方只需要链接 `Nebula::DocxExport`。`Exporter::exportMarkdown`
接收当前编辑缓冲区、源文档路径和目标路径；转换在独立进程中进行，
报告开始、完成、取消和失败状态；完成后在目标目录原子替换文件。调用方
可以显示非阻塞等待界面并调用 `cancel()` 终止当前 worker。

发布目录必须包含：

```text
docx-runtime/
  nebula_docx_worker.exe
  python312.dll
  python/
  app/nebula_docx/
```

编辑器会从自身目录下的 `docx-runtime` 查找这些文件。开发和测试可分别
使用 `NEBULA_DOCX_WORKER`、`NEBULA_DOCX_PYTHON_HOME` 和
`NEBULA_DOCX_APP_DIR` 指向构建产物。应用包使用
`scripts/stage-docx-runtime.ps1` 组装固定版本的 Python 3.12 和所有二进制
依赖，不读取开发机的 Python 环境变量或全局 `site-packages`。

## 当前转换范围

- 标题、段落、强调、删除线、高亮、链接、引用、有序/无序与嵌套列表
- GFM 表格、列对齐、表头重复、行内代码和围栏代码块
- 有序列表独立重新编号，并保留 Markdown 指定的起始编号
- 本地图片、PNG/JPEG/GIF/BMP/WebP Data URL、图注、宽度限制和替代文字
- `$...$`、`$$...$$`、`\(...\)` 和 `\[...\]` 转换为 Word 原生 OMML
- 编辑器预渲染的 Mermaid、Graphviz、PlantUML 和思维导图嵌入为打印级 PNG
- 表格按内容分配固定列宽、限制在正文宽度内并禁止单行跨页拆开
- 图片同时限制宽度和高度，段落启用孤行控制，标题与正文保持分页关系
- A4 页面、打印样式、中文字体、可编辑正文和页脚页码

Word 原生脚注、内部双链、GitHub Alert 和原始 HTML 目前会保留可读内容，
并通过警告说明其降级方式。缺少预渲染结果的图表仍回退为代码；公式转换失败
时保留 LaTeX 原文。远程图片默认不会在导出时联网下载。

## Python 依赖与测试

生产依赖固定于 `python/requirements.txt`；`python/requirements-dev.txt`
只用于本地测试。转换测试不依赖 Qt：

```powershell
$env:PYTHONPATH = "modules/nebula_docx_export/python"
python -m pytest modules/nebula_docx_export/python/tests
```

`nebula_docx_export_tests` 还会启动真正的原生 worker，验证 JSON 往返、
独立进程生成文件及结构化警告。转换测试验证 DOCX 容器和 OOXML 内容；
Windows 发布前仍应在目标 Microsoft Word 版本中人工打开代表性文档检查分页。
