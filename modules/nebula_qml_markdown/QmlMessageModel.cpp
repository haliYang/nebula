#include "QmlMessageModel.h"

#include "nebula/markdown/MarkdownRenderer.h"
#include "QmlMarkdownBlocks.h"

QmlMessageModel::QmlMessageModel(QObject* parent)
    : QAbstractListModel(parent)
{
}

int QmlMessageModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant QmlMessageModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size()) {
        return QVariant();
    }
    const Row& row = m_rows.at(index.row());
    switch (role) {
    case RoleName:
        return row.message.role == ChatRole::User
            ? QStringLiteral("user") : QStringLiteral("assistant");
    case Html:
        return row.html;
    case ReasoningHtml:
        return row.reasoningHtml;
    case Blocks:
        return row.blocks;
    case ReasoningBlocks:
        return row.reasoningBlocks;
    case PlainContent:
        return row.message.content;
    case PlainReasoning:
        return row.message.reasoning;
    case IsError:
        return row.message.error;
    case IsStreaming:
        return row.streaming;
    default:
        return QVariant();
    }
}

QHash<int, QByteArray> QmlMessageModel::roleNames() const
{
    return {
        {RoleName, "roleName"},
        {Html, "html"},
        {ReasoningHtml, "reasoningHtml"},
        {Blocks, "blocks"},
        {ReasoningBlocks, "reasoningBlocks"},
        {PlainContent, "plainContent"},
        {PlainReasoning, "plainReasoning"},
        {IsError, "isError"},
        {IsStreaming, "isStreaming"}
    };
}

void QmlMessageModel::setMessages(
    const ChatMessages& messages, int streamingIndex)
{
    beginResetModel();
    m_rows.clear();
    m_rows.reserve(messages.size());
    for (int index = 0; index < messages.size(); ++index) {
        Row row;
        row.message = messages.at(index);
        row.html = safeHtml(row.message.content);
        row.reasoningHtml = safeHtml(row.message.reasoning);
        row.blocks = QmlMarkdownBlocks::parse(row.message.content);
        row.reasoningBlocks =
            QmlMarkdownBlocks::parse(row.message.reasoning);
        row.streaming = index == streamingIndex;
        m_rows.append(row);
    }
    endResetModel();
}

void QmlMessageModel::updateMessage(
    int index, const ChatMessage& message, bool streaming)
{
    if (index < 0 || index >= m_rows.size()) {
        return;
    }
    Row& row = m_rows[index];
    QVector<int> changedRoles;
    if (row.message.content != message.content) {
        row.html = safeHtml(message.content);
        row.blocks = QmlMarkdownBlocks::parse(message.content);
        changedRoles << Html << Blocks << PlainContent;
    }
    if (row.message.reasoning != message.reasoning) {
        row.reasoningHtml = safeHtml(message.reasoning);
        row.reasoningBlocks =
            QmlMarkdownBlocks::parse(message.reasoning);
        changedRoles << ReasoningHtml << ReasoningBlocks << PlainReasoning;
    }
    if (row.message.error != message.error) {
        changedRoles << IsError;
    }
    if (row.streaming != streaming) {
        changedRoles << IsStreaming;
    }

    // 内容与思考过程是两条独立流。仅正文增长时不再重复解析整段思考内容，
    // 反之亦然；这能显著降低 deepseek-reasoner 输出的重复工作量。
    row.message = message;
    row.streaming = streaming;
    if (!changedRoles.isEmpty()) {
        emit dataChanged(this->index(index, 0), this->index(index, 0),
                         changedRoles);
    }
}

void QmlMessageModel::setStreamingIndex(int index)
{
    for (int row = 0; row < m_rows.size(); ++row) {
        const bool streaming = row == index;
        if (m_rows[row].streaming == streaming) {
            continue;
        }
        m_rows[row].streaming = streaming;
        emit dataChanged(this->index(row, 0), this->index(row, 0),
                         {IsStreaming});
    }
}

QString QmlMessageModel::safeHtml(const QString& markdown)
{
    if (markdown.isEmpty()) {
        return QString();
    }
    return MarkdownRenderer::toHtml(markdown);
}

