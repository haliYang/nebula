#pragma once

#include "nebula/conversation/Conversation.h"

#include <QString>
#include <QVector>

/**
 * @brief 会话文件的读写入口。
 *
 * 保存时使用 QSaveFile 先写临时文件再原子替换，避免程序中断时留下
 * 半截 JSON。构造参数可用于测试或 --data-file 指定独立数据文件。
 */
class ConversationStore
{
public:
    explicit ConversationStore(QString filePath = QString());

    QString filePath() const;
    /// 读取会话；文件不存在视为空列表而不是错误。
    bool load(QVector<Conversation>* conversations, QString* error = nullptr) const;
    /// 原子写入全部会话。
    bool save(const QVector<Conversation>& conversations, QString* error = nullptr) const;

private:
    QString m_filePath;
};


