# Nebula Data Explorer

本地数据探查插件，支持：

- CSV、TSV、XLSX、JSON 和 JSONL。
- XLSX 多工作表切换。
- 全局搜索、列排序、数值列统计。
- 分组计数、求和与平均值。
- 柱状图、折线图和饼图。
- 导出 CSV、Markdown 表格、SVG 和 PNG，或直接插入 Markdown。

数据不会上传到网络。CSV/TSV/JSON 使用插件内置解析器，XLSX 由
`read-excel-file` 在 WebEngine 本地解析。
