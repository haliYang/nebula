# Nebula::ChatCore

面向 Qt Core/Network 的 OpenAI-compatible 聊天协议模块，可独立用于其他
Qt 应用，不依赖任何 Nebula UI。

## 能力

- `ChatMessage`、`ChatRole` 和稳定 JSON 序列化。
- 增量 SSE 解帧，支持任意网络分包和 CRLF。
- 流式/非流式 Chat Completions 请求。
- `content`、`reasoning_content`、完成原因和错误映射。
- OpenAI-compatible `tools` 请求、流式 `tool_calls` 增量合并、`tool` 结果消息
  和工具调用持久化。
- 主动取消，并保证一次请求只产生一个结束信号。

## 接入

```cmake
add_subdirectory(path/to/nebula_chat_core)
target_link_libraries(MyApp PRIVATE Nebula::ChatCore)
```

```cpp
#include <nebula/chat/ChatClient.h>

ChatClient client;
connect(&client, &ChatClient::contentDelta,
    this, [](const QString& text) { /* 追加流式文本 */ });
connect(&client, &ChatClient::completed,
    this, [](const QString&) { /* 请求完成 */ });
client.send(request);
```
