# Nebula built-in Skills

这些 Skill 使用 Nebula 自己的 `manifest.json + SKILL.md` 格式，不依赖
ZDitor 的工具、私有清单、Excalidraw 画布或应用设置接口。

## 从本地 ZDitor Skills 整理

| ZDitor 来源 | Nebula Skill | 处理方式 |
| --- | --- | --- |
| `zditor-md` | `nebula-markdown-authoring` | 改为 Nebula 支持的 Markdown、公式和离线图表语法 |
| `zditor-documents` | `nebula-document-editing` | 保留安全编辑方法，文档读写改由 Nebula 宿主完成 |
| `zditor-data-analysis` | `nebula-data-analysis` | 移除 ZDitor 执行工具假设，保留可复核分析规则 |
| `zditor-visualize` | `nebula-data-visualization` | 改为 ECharts、Mermaid、Graphviz 和 PlantUML |
| `zditor-excalidraw`、`zditor-canvas-design` | `nebula-diagram-authoring`、`nebula-visual-design` | 只保留图表和视觉设计原则，不移植专有画布工具 |
| `zditor-skill-creator` | `nebula-skill-authoring` | 改为 Nebula 清单、编辑器动作和本地测试流程 |
| `zditor-ops` | 未移植 | 其内容几乎全部依赖 ZDitor 私有设置和操作工具 |

这些文件是面向 Nebula 的改写版本，不包含 ZDitor 的运行时、工具调用协议或
专有资源。
