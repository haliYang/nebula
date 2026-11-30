#include "McpServerDialog.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace {
QIcon themedIcon(const QString& name)
{
    return Nebula::Icons::icon(
        name, 16,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}
} // namespace

McpServerDialog::McpServerDialog(
    const Nebula::Mcp::ServerDefinition& server,
    QWidget* parent)
    : QDialog(parent)
    , m_server(server)
{
    setObjectName(QStringLiteral("McpServerDialog"));
    setWindowTitle(
        server.id.isEmpty()
            ? tr("添加 MCP Server")
            : tr("编辑 MCP Server"));
    setModal(true);
    resize(620, 540);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 18, 18, 16);
    layout->setSpacing(12);
    auto* notice = new QLabel(
        tr("MCP Server 只会在你点击“连接”后启动本地进程。"
           "配置与环境变量会以明文保存在应用数据目录。"),
        this);
    notice->setObjectName(QStringLiteral("McpDialogNotice"));
    notice->setWordWrap(true);
    layout->addWidget(notice);

    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_name = new QLineEdit(server.name, this);
    m_name->setObjectName(QStringLiteral("McpServerName"));
    m_id = new QLineEdit(server.id, this);
    m_id->setObjectName(QStringLiteral("McpServerId"));
    m_id->setPlaceholderText(QStringLiteral("local-tools"));
    m_id->setToolTip(
        tr("仅使用小写字母、数字、点、下划线和连字符。"));

    auto* commandRow = new QWidget(this);
    auto* commandLayout = new QHBoxLayout(commandRow);
    commandLayout->setContentsMargins(0, 0, 0, 0);
    commandLayout->setSpacing(6);
    m_command = new QLineEdit(server.command, commandRow);
    m_command->setObjectName(QStringLiteral("McpServerCommand"));
    m_command->setPlaceholderText(
        QStringLiteral("npx -y @modelcontextprotocol/server-example"));
    auto* browse = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_folder_open_20_regular")),
        QString(), commandRow);
    browse->setObjectName(QStringLiteral("McpBrowseCommand"));
    browse->setToolTip(tr("选择本地可执行文件"));
    browse->setFixedSize(32, 30);
    commandLayout->addWidget(m_command, 1);
    commandLayout->addWidget(browse);

    m_workingDirectory =
        new QLineEdit(server.workingDirectory, this);
    m_workingDirectory->setObjectName(
        QStringLiteral("McpWorkingDirectory"));
    m_arguments = new QPlainTextEdit(this);
    m_arguments->setObjectName(QStringLiteral("McpArguments"));
    m_arguments->setPlaceholderText(
        tr("每行一个参数，不需要引号包裹整行。"));
    m_arguments->setTabChangesFocus(true);
    m_arguments->setPlainText(server.arguments.join(QLatin1Char('\n')));
    m_arguments->setMaximumHeight(125);
    m_environment = new QPlainTextEdit(this);
    m_environment->setObjectName(QStringLiteral("McpEnvironment"));
    m_environment->setPlaceholderText(
        QStringLiteral("KEY=VALUE\nREAD_ONLY=1"));
    m_environment->setTabChangesFocus(true);
    QStringList environmentLines;
    for (auto it = server.environment.cbegin();
         it != server.environment.cend(); ++it) {
        environmentLines.append(
            QStringLiteral("%1=%2").arg(it.key(), it.value()));
    }
    environmentLines.sort();
    m_environment->setPlainText(
        environmentLines.join(QLatin1Char('\n')));
    m_environment->setMaximumHeight(105);
    m_enabled = new QCheckBox(tr("允许连接此 Server"), this);
    m_enabled->setObjectName(QStringLiteral("McpServerEnabled"));
    m_enabled->setChecked(server.id.isEmpty() ? true : server.enabled);

    form->addRow(tr("名称"), m_name);
    form->addRow(tr("ID"), m_id);
    form->addRow(tr("启动命令"), commandRow);
    form->addRow(tr("工作目录"), m_workingDirectory);
    form->addRow(tr("参数"), m_arguments);
    form->addRow(tr("环境变量"), m_environment);
    form->addRow(QString(), m_enabled);
    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox(
        QDialogButtonBox::Save | QDialogButtonBox::Cancel,
        this);
    buttons->button(QDialogButtonBox::Save)->setText(tr("保存"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(
        buttons, &QDialogButtonBox::accepted,
        this, &McpServerDialog::accept);
    connect(
        buttons, &QDialogButtonBox::rejected,
        this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, tr("选择 MCP Server 可执行文件"));
        if (!path.isEmpty()) {
            m_command->setText(QDir::toNativeSeparators(path));
        }
    });
}

Nebula::Mcp::ServerDefinition McpServerDialog::server() const
{
    Nebula::Mcp::ServerDefinition result = m_server;
    result.name = m_name->text().trimmed();
    result.id = m_id->text().trimmed();
    result.command = m_command->text().trimmed();
    result.workingDirectory =
        m_workingDirectory->text().trimmed();
    result.enabled = m_enabled->isChecked();
    result.arguments.clear();
    for (const QString& line :
         m_arguments->toPlainText().split(
             QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        result.arguments.append(line);
    }
    result.environment.clear();
    for (const QString& line :
         m_environment->toPlainText().split(
             QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const int separator = line.indexOf(QLatin1Char('='));
        if (separator <= 0) {
            continue;
        }
        const QString key = line.left(separator).trimmed();
        if (!key.isEmpty()) {
            result.environment.insert(
                key, line.mid(separator + 1));
        }
    }
    return result;
}

void McpServerDialog::accept()
{
    const Nebula::Mcp::ServerDefinition result = server();
    if (result.name.isEmpty() || result.id.isEmpty()
        || result.command.isEmpty()) {
        QMessageBox::warning(
            this, tr("信息不完整"),
            tr("名称、ID 和启动命令不能为空。"));
        return;
    }
    for (const QString& line :
         m_environment->toPlainText().split(
             QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (line.indexOf(QLatin1Char('=')) <= 0) {
            QMessageBox::warning(
                this, tr("环境变量无效"),
                tr("每行必须使用 KEY=VALUE 格式：%1").arg(line));
            return;
        }
    }
    QDialog::accept();
}
