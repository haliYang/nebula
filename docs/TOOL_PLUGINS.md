# 进程隔离 Tool 插件

工具插件以独立进程运行，宿主和工具之间使用单行 JSON-RPC。

## 目录结构

```text
plugins/tools/echo/
├── tool.json
├── nebula_tool_echo.exe
└── README.md
```

## tool.json

```json
{
  "apiVersion": 1,
  "id": "echo",
  "name": "Echo Tool",
  "description": "回显参数",
  "executable": "nebula_tool_echo.exe",
  "permissions": []
}
```

`executable` 支持相对于清单目录的路径。`permissions` 用于声明工具需要的
目录、命令或网络能力，正式开放第三方工具前必须由 UI 审批并由宿主执行边界
检查。

## JSON-RPC

请求：

```json
{
  "jsonrpc": "2.0",
  "id": "tool-1",
  "method": "tools/call",
  "params": {
    "path": "README.md"
  }
}
```

成功响应：

```json
{
  "jsonrpc": "2.0",
  "id": "tool-1",
  "result": {
    "content": "..."
  }
}
```

错误响应使用标准 `error` 对象。宿主会校验响应 ID，并在超时后终止子进程。

## 安全边界

- 工具进程崩溃不会直接带崩 GUI 进程。
- 宿主设置超时并主动终止失控进程。
- 工具输出必须是合法 JSON。
- 权限字段和真实沙箱执行仍需在正式工具接入前完善。
- 不建议用进程插件替代纯数据主题包或 Markdown 解析插件。
