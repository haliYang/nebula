#pragma once

#include <QByteArray>
#include <QList>

/**
 * @brief 增量 Server-Sent Events 解帧器。
 *
 * 网络层收到的字节块没有固定边界，可能把一行、一个 JSON 或 CRLF
 * 拆成多段。本类只在遇到完整行/空事件边界时产出 data 字段，并在
 * 连接结束时通过 finish() 刷出没有尾随空行的最后一个事件。
 */
class SseParser
{
public:
    /// 追加任意字节块，返回本次已经完整的 data 事件。
    QList<QByteArray> feed(const QByteArray& bytes);
    /// 连接结束时刷出缓冲区中的尾事件。
    QList<QByteArray> finish();
    /// 丢弃当前请求残留的缓冲状态。
    void reset();

private:
    void consumeLine(const QByteArray& rawLine, QList<QByteArray>* events);
    void dispatch(QList<QByteArray>* events);

    QByteArray m_buffer;
    QByteArray m_eventData;
    bool m_hasEventData = false;
};


