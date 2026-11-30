# Nebula MCP Runtime

UI-independent MCP server configuration, stdio connection management, tool
discovery, and manual tool invocation.

The runtime supports local stdio servers first. Servers are never started at
application startup: `connectServer()` must be called after an explicit user
action. The runtime sends MCP `initialize`, `notifications/initialized`,
`tools/list`, and `tools/call` messages as newline-delimited JSON-RPC 2.0.

Configuration is stored in the JSON file supplied by the host. Environment
variables and arguments are persisted in that file, so secret values should be
supplied through the user's environment where possible.

The runtime intentionally has no HTTP transport, automatic tool execution, or
document-content injection. Those capabilities require a separate permission
and approval layer.
