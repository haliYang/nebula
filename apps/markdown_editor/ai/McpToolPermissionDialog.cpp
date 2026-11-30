#include "McpToolPermissionDialog.h"

#include <nebula/mcp/McpRuntime.h>

#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace {
void addPermission(
    QComboBox* combo,
    Nebula::Mcp::ToolPermission permission)
{
    combo->addItem(
        Nebula::Mcp::Runtime::permissionLabel(permission),
        static_cast<int>(permission));
}
} // namespace

McpToolPermissionDialog::McpToolPermissionDialog(
    Nebula::Mcp::Runtime* runtime,
    const QString& serverId,
    QWidget* parent)
    : QDialog(parent)
    , m_runtime(runtime)
    , m_serverId(serverId)
{
    setObjectName(QStringLiteral("McpToolPermissionDialog"));
    setWindowTitle(tr("MCP 工具权限"));
    setModal(true);
    resize(720, 460);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 16);
    layout->setSpacing(12);
    auto* notice = new QLabel(
        tr("“每次询问”会在模型请求工具时显示参数并等待确认。"
           "“始终允许”会跳过后续审批，请只对可信工具启用。"),
        this);
    notice->setObjectName(QStringLiteral("McpPermissionNotice"));
    notice->setWordWrap(true);
    layout->addWidget(notice);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("McpPermissionTable"));
    m_table->setColumnCount(3);
    m_table->setHorizontalHeaderLabels(
        {tr("工具"), tr("安全提示"), tr("AI 授权")});
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(
        0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(
        1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(
        2, QHeaderView::Fixed);
    m_table->setColumnWidth(2, 130);
    m_table->setSelectionMode(QAbstractItemView::NoSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(false);
    m_table->verticalHeader()->hide();

    const QVector<Nebula::Mcp::ToolDefinition> tools =
        m_runtime->tools(m_serverId);
    m_table->setRowCount(tools.size());
    for (int row = 0; row < tools.size(); ++row) {
        const Nebula::Mcp::ToolDefinition& tool = tools.at(row);
        auto* name = new QTableWidgetItem(
            tool.title.isEmpty()
                ? tool.name
                : QStringLiteral("%1\n%2")
                      .arg(tool.title, tool.name));
        name->setData(Qt::UserRole, tool.name);
        name->setToolTip(tool.description);
        m_table->setItem(row, 0, name);
        m_table->setItem(
            row, 1,
            new QTableWidgetItem(
                tool.readOnly ? tr("只读声明") : tr("可能有副作用")));
        auto* permission = new QComboBox(m_table);
        addPermission(permission, Nebula::Mcp::ToolPermission::Ask);
        addPermission(permission, Nebula::Mcp::ToolPermission::Allow);
        addPermission(permission, Nebula::Mcp::ToolPermission::Deny);
        const int current = permission->findData(
            static_cast<int>(
                m_runtime->toolPermission(
                    m_serverId, tool.name)));
        permission->setCurrentIndex(qMax(0, current));
        m_table->setCellWidget(row, 2, permission);
        m_table->setRowHeight(row, 42);
    }
    layout->addWidget(m_table, 1);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel,
        this);
    buttons->button(QDialogButtonBox::Save)->setText(tr("保存"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(
        buttons, &QDialogButtonBox::accepted,
        this, &McpToolPermissionDialog::accept);
    connect(
        buttons, &QDialogButtonBox::rejected,
        this, &QDialog::reject);
    layout->addWidget(buttons);
}

void McpToolPermissionDialog::accept()
{
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem* name = m_table->item(row, 0);
        auto* combo = qobject_cast<QComboBox*>(
            m_table->cellWidget(row, 2));
        if (!name || !combo) {
            continue;
        }
        const auto permission =
            static_cast<Nebula::Mcp::ToolPermission>(
                combo->currentData().toInt());
        QString error;
        if (!m_runtime->setToolPermission(
                m_serverId,
                name->data(Qt::UserRole).toString(),
                permission, &error)) {
            QMessageBox::warning(
                this, tr("保存工具权限失败"), error);
            return;
        }
    }
    QDialog::accept();
}
