# Echo Tool

进程隔离工具插件协议示例。宿主启动独立进程，通过 stdin/stdout 发送：

```json
{"jsonrpc":"2.0","id":"tool-1","method":"tools/call","params":{"message":"hello"}}
```

工具返回：

```json
{"jsonrpc":"2.0","id":"tool-1","result":{"tool":"echo","arguments":{"message":"hello"}}}
```
