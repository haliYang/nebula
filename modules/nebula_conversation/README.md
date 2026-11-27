# Nebula::Conversation

可独立复用的会话与消息持久化模块。

## 能力

- 新会话 UUID、创建时间和最后修改时间。
- 从首条用户消息生成紧凑标题。
- 消息和会话的稳定 JSON 格式。
- 使用 `QSaveFile` 原子写入，避免中断后留下半截会话文件。
- 支持指定文件路径，不强制使用 Nebula 的应用数据目录。

```cpp
#include <nebula/conversation/ConversationStore.h>

ConversationStore store(QStringLiteral("C:/data/conversations.json"));
QVector<Conversation> conversations;
QString error;
if (!store.load(&conversations, &error)) {
    // 处理错误
}
```

模块依赖 `Nebula::ChatCore` 和 Qt Core。
