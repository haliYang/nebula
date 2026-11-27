#include "nebula/conversation/ConversationStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

#include <utility>

namespace {
QString defaultStorePath()
{
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    return QDir(directory).filePath(QStringLiteral("conversations.json"));
}
}

ConversationStore::ConversationStore(QString filePath)
    : m_filePath(filePath.isEmpty() ? defaultStorePath() : std::move(filePath))
{
}

QString ConversationStore::filePath() const
{
    return m_filePath;
}

bool ConversationStore::load(
    QVector<Conversation>* conversations, QString* error) const
{
    if (!conversations) {
        if (error) {
            *error = QStringLiteral("无效的会话输出地址");
        }
        return false;
    }

    conversations->clear();
    // 首次启动没有会话文件是正常情况，不应弹错误提示。
    QFile file(m_filePath);
    if (!file.exists()) {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法读取会话文件：%1").arg(file.errorString());
        }
        return false;
    }

    // 先完整解析再构造对象，避免损坏文件让界面进入半加载状态。
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        if (error) {
            *error = QStringLiteral("会话文件格式损坏：%1").arg(parseError.errorString());
        }
        return false;
    }

    for (const QJsonValue& value : document.array()) {
        if (value.isObject()) {
            conversations->append(Conversation::fromJson(value.toObject()));
        }
    }
    return true;
}

bool ConversationStore::save(
    const QVector<Conversation>& conversations, QString* error) const
{
    const QFileInfo info(m_filePath);
    if (!QDir().mkpath(info.absolutePath())) {
        if (error) {
            *error = QStringLiteral("无法创建数据目录：%1").arg(info.absolutePath());
        }
        return false;
    }

    QJsonArray array;
    for (const Conversation& conversation : conversations) {
        array.append(conversation.toJson());
    }

    // QSaveFile 在 commit() 时才替换目标文件，写入失败会保留旧文件。
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) {
            *error = QStringLiteral("无法写入会话文件：%1").arg(file.errorString());
        }
        return false;
    }

    if (file.write(QJsonDocument(array).toJson(QJsonDocument::Indented)) < 0
        || !file.commit()) {
        if (error) {
            *error = QStringLiteral("保存会话失败：%1").arg(file.errorString());
        }
        return false;
    }
    return true;
}


