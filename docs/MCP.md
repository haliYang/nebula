# MCP 扩展

Markdown 编辑器的“AI 扩展 > MCP”页面用于管理本地 stdio MCP Server。
本阶段支持：

- 添加、编辑、启用、停用和移除 Server 配置。
- 用户确认后启动独立进程。
- MCP `initialize` 握手与 `tools/list` 工具发现。
- 手动选择工具并输入 JSON 参数调用 `tools/call`。
- 已连接工具可暴露给 AI 对话；模型调用默认逐次审批。
- 每个工具可配置“每次询问”“始终允许”或“始终拒绝”，策略持久化保存。
- 工具结果以标准 `tool` 消息回传给模型，并继续同一轮对话。
- 查看连接状态、错误信息、工具说明和只读提示。

Server 不会在程序启动时自动运行，也不会自动读取当前 Markdown 文档。

## 配置文件

配置保存在应用数据目录：

```text
Nebula/Nebula Markdown Editor/extensions/mcp.json
```

格式如下：

```json
{
  "version": 1,
  "servers": [
    {
      "id": "local-tools",
      "name": "Local Tools",
      "command": "node",
      "arguments": ["server.js", "--stdio"],
      "workingDirectory": "C:/tools/mcp-server",
      "environment": {
        "READ_ONLY": "1"
      },
      "enabled": true
    }
  ]
}
```

Server ID 只允许小写字母、数字、点、下划线和连字符。命令参数每行一个，
环境变量使用 `KEY=VALUE` 格式。环境变量目前以明文保存，敏感值应尽量通过
系统环境变量提供。

## 协议

运行时使用换行分隔的 JSON-RPC 2.0，在 stdin/stdout 上依次发送：

1. `initialize`
2. `notifications/initialized`
3. `tools/list`
4. 用户手动请求的 `tools/call`

stderr 作为诊断信息处理。非法 JSON、超过 4 MB 的单次输出、请求超时或进程
异常退出都会结束当前连接。

## 安全边界

- MCP 进程继承系统环境变量以及配置中显式添加的变量。
- 启动前会显示完整命令并要求确认。
- 连接只存在于当前应用进程；断开或退出程序时会终止子进程。
- 手动调用需要用户选择工具并填写参数。
- 只有当前已连接 Server 的工具会暴露给模型。
- 模型不能直接执行工具；默认每次调用都会显示 Server、工具、参数和副作用
  提示，用户选择“允许一次”后才会进入 MCP Runtime。
- “始终允许”是用户显式设置的持久化例外，会跳过后续审批；
  “始终拒绝”会在 Runtime 调用前直接返回错误结果。
- 工具结果和后续模型回答会以普通会话消息持久化，最多自动执行 6 轮工具调用。
- HTTP/SSE MCP 尚未包含在本阶段。
