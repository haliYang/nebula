#include "nebula/chat/SseParser.h"

QList<QByteArray> SseParser::feed(const QByteArray& bytes)
{
    QList<QByteArray> events;
    m_buffer.append(bytes);

    // 只消费完整换行；未完成的行留在 m_buffer 等待下一次 readyRead。
    int newline = -1;
    while ((newline = m_buffer.indexOf('\n')) >= 0) {
        QByteArray line = m_buffer.left(newline);
        m_buffer.remove(0, newline + 1);
        if (line.endsWith('\r')) {
            line.chop(1);
        }
        consumeLine(line, &events);
    }
    return events;
}

QList<QByteArray> SseParser::finish()
{
    QList<QByteArray> events;
    // 某些服务发送最后一个 data 后直接断开，不一定补空行。
    if (!m_buffer.isEmpty()) {
        QByteArray line = m_buffer;
        m_buffer.clear();
        if (line.endsWith('\r')) {
            line.chop(1);
        }
        consumeLine(line, &events);
    }
    dispatch(&events);
    return events;
}

void SseParser::reset()
{
    m_buffer.clear();
    m_eventData.clear();
    m_hasEventData = false;
}

void SseParser::consumeLine(const QByteArray& rawLine, QList<QByteArray>* events)
{
    // 空行表示一个 SSE 事件结束；注释行只用于 keep-alive，不进入 JSON。
    if (rawLine.isEmpty()) {
        dispatch(events);
        return;
    }
    if (rawLine.startsWith(':')) {
        return;
    }

    const int colon = rawLine.indexOf(':');
    const QByteArray field = colon < 0 ? rawLine : rawLine.left(colon);
    QByteArray value = colon < 0 ? QByteArray() : rawLine.mid(colon + 1);
    if (value.startsWith(' ')) {
        value.remove(0, 1);
    }

    // OpenAI 兼容服务主要使用 data 字段，其他字段如 event/id 当前忽略。
    if (field == "data") {
        if (m_hasEventData) {
            m_eventData.append('\n');
        }
        m_eventData.append(value);
        m_hasEventData = true;
    }
}

void SseParser::dispatch(QList<QByteArray>* events)
{
    if (m_hasEventData) {
        events->append(m_eventData);
        m_eventData.clear();
        m_hasEventData = false;
    }
}


