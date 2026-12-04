#include "AiExtensionsPage.h"

#include "McpServerDialog.h"
#include "McpToolPermissionDialog.h"
#include "SkillMarketPage.h"
#include "../extensions/ExtensionMarketPage.h"

#include <nebula/extensions/ExtensionMarket.h>
#include <nebula/extensions/ExtensionRuntime.h>
#include <nebula/icons/IconCatalog.h>
#include <nebula/mcp/McpRuntime.h>
#include <nebula/skills/SkillRuntime.h>
#include <nebula/skills/SkillMarket.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QFileDialog>
#include <QComboBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTextBrowser>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {
QIcon themedIcon(const QString& name, int size)
{
    return Nebula::Icons::icon(
        name, size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}

QString sourceBadge(Nebula::Skills::Source source)
{
    return Nebula::Skills::Runtime::sourceLabel(source);
}
}

AiExtensionsPage::AiExtensionsPage(
    Nebula::Skills::Runtime* runtime,
    Nebula::Extensions::Runtime* extensionRuntime,
    Nebula::Mcp::Runtime* mcpRuntime,
    QWidget* parent)
    : QWidget(parent)
    , m_runtime(runtime)
    , m_extensionRuntime(extensionRuntime)
    , m_mcpRuntime(mcpRuntime)
{
    setObjectName(QStringLiteral("AiExtensionsPage"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 14, 18, 16);
    layout->setSpacing(10);

    auto* heading = new QHBoxLayout;
    auto* title = new QLabel(tr("扩展中心"), this);
    title->setObjectName(QStringLiteral("AiExtensionsTitle"));
    m_statusLabel = new QLabel(
        tr("管理 Skills、Web 插件与 MCP 工具。"),
        this);
    m_statusLabel->setObjectName(
        QStringLiteral("AiExtensionsStatus"));
    m_refreshButton = new QToolButton(this);
    m_refreshButton->setObjectName(
        QStringLiteral("AiExtensionsRefresh"));
    m_refreshButton->setToolTip(tr("重新扫描 Skills"));
    m_refreshButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_arrow_clockwise_20_regular"), 16));
    m_refreshButton->setAutoRaise(true);
    m_refreshButton->setFixedSize(30, 30);
    heading->addWidget(title);
    heading->addSpacing(8);
    heading->addWidget(m_statusLabel, 1);
    heading->addWidget(m_refreshButton);
    layout->addLayout(heading);

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("AiExtensionsTabs"));
    layout->addWidget(tabs, 1);

    auto* skillsPage = new QWidget(tabs);
    auto* skillsLayout = new QVBoxLayout(skillsPage);
    skillsLayout->setContentsMargins(0, 10, 0, 0);
    skillsLayout->setSpacing(8);

    auto* actions = new QHBoxLayout;
    m_importButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_folder_open_20_regular"), 16),
        tr("导入 Skill 文件夹"), skillsPage);
    m_importButton->setObjectName(QStringLiteral("SkillImportButton"));
    m_removeButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_delete_20_regular"), 16),
        tr("移除"), skillsPage);
    m_removeButton->setObjectName(QStringLiteral("SkillRemoveButton"));
    actions->addWidget(m_importButton);
    actions->addWidget(m_removeButton);
    actions->addStretch(1);
    skillsLayout->addLayout(actions);

    auto* splitter = new QSplitter(Qt::Horizontal, skillsPage);
    splitter->setChildrenCollapsible(false);
    m_skillList = new QListWidget(splitter);
    m_skillList->setObjectName(QStringLiteral("SkillList"));
    m_skillList->setMinimumWidth(250);
    m_skillList->setAlternatingRowColors(false);
    m_skillDetailTabs = new QTabWidget(splitter);
    m_skillDetailTabs->setObjectName(
        QStringLiteral("SkillDetailTabs"));
    m_details = new QTextBrowser(m_skillDetailTabs);
    m_details->setObjectName(QStringLiteral("SkillDetails"));
    m_details->setOpenExternalLinks(false);
    m_skillDetailTabs->addTab(m_details, tr("Skill 详情"));
    auto* resourcePage = new QWidget(m_skillDetailTabs);
    auto* resourceLayout = new QVBoxLayout(resourcePage);
    resourceLayout->setContentsMargins(6, 8, 6, 6);
    resourceLayout->setSpacing(6);
    m_skillResourceCombo = new QComboBox(resourcePage);
    m_skillResourceCombo->setObjectName(
        QStringLiteral("SkillResourceSelector"));
    m_skillResourcePreview = new QTextBrowser(resourcePage);
    m_skillResourcePreview->setObjectName(
        QStringLiteral("SkillResourcePreview"));
    m_skillResourcePreview->setOpenExternalLinks(false);
    resourceLayout->addWidget(m_skillResourceCombo);
    resourceLayout->addWidget(m_skillResourcePreview, 1);
    m_skillDetailTabs->addTab(resourcePage, tr("参考资源"));
    splitter->addWidget(m_skillList);
    splitter->addWidget(m_skillDetailTabs);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({300, 640});
    skillsLayout->addWidget(splitter, 1);
    tabs->addTab(skillsPage, tr("Skills"));

    auto* mcpPage = new QWidget(tabs);
    auto* mcpLayout = new QVBoxLayout(mcpPage);
    mcpLayout->setContentsMargins(0, 10, 0, 0);
    mcpLayout->setSpacing(8);
    auto* mcpNotice = new QLabel(
        tr("服务器只会在用户点击“连接”后启动。工具可以手动调用，"
           "也可以由 AI 在对话中请求；调用遵循每个工具的"
           "“每次询问 / 始终允许 / 始终拒绝”策略。"
           "不会自动读取或发送当前文档。"),
        mcpPage);
    mcpNotice->setObjectName(QStringLiteral("McpRuntimeNotice"));
    mcpNotice->setWordWrap(true);
    mcpLayout->addWidget(mcpNotice);

    auto* mcpActions = new QHBoxLayout;
    m_mcpAddButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_add_20_regular"), 16),
        tr("添加 Server"), mcpPage);
    m_mcpAddButton->setObjectName(QStringLiteral("McpAddButton"));
    m_mcpEditButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_edit_20_regular"), 16),
        tr("编辑"), mcpPage);
    m_mcpEditButton->setObjectName(QStringLiteral("McpEditButton"));
    m_mcpRemoveButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_delete_20_regular"), 16),
        tr("移除"), mcpPage);
    m_mcpRemoveButton->setObjectName(QStringLiteral("McpRemoveButton"));
    m_mcpConnectButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_link_20_regular"), 16),
        tr("连接"), mcpPage);
    m_mcpConnectButton->setObjectName(QStringLiteral("McpConnectButton"));
    m_mcpCallButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_wrench_20_regular"), 16),
        tr("调用工具"), mcpPage);
    m_mcpCallButton->setObjectName(QStringLiteral("McpCallToolButton"));
    m_mcpPermissionButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_shield_20_regular"), 16),
        tr("工具权限"), mcpPage);
    m_mcpPermissionButton->setObjectName(
        QStringLiteral("McpToolPermissionButton"));
    mcpActions->addWidget(m_mcpAddButton);
    mcpActions->addWidget(m_mcpEditButton);
    mcpActions->addWidget(m_mcpRemoveButton);
    mcpActions->addSpacing(12);
    mcpActions->addWidget(m_mcpConnectButton);
    mcpActions->addWidget(m_mcpCallButton);
    mcpActions->addWidget(m_mcpPermissionButton);
    mcpActions->addStretch(1);
    mcpLayout->addLayout(mcpActions);

    auto* mcpSplitter = new QSplitter(Qt::Horizontal, mcpPage);
    mcpSplitter->setChildrenCollapsible(false);
    m_mcpList = new QListWidget(mcpSplitter);
    m_mcpList->setObjectName(QStringLiteral("McpServerList"));
    m_mcpList->setMinimumWidth(250);
    m_mcpList->setAlternatingRowColors(false);
    m_mcpDetails = new QTextBrowser(mcpSplitter);
    m_mcpDetails->setObjectName(QStringLiteral("McpServerDetails"));
    m_mcpDetails->setOpenExternalLinks(false);
    mcpSplitter->addWidget(m_mcpList);
    mcpSplitter->addWidget(m_mcpDetails);
    mcpSplitter->setStretchFactor(0, 1);
    mcpSplitter->setStretchFactor(1, 2);
    mcpSplitter->setSizes({300, 640});
    mcpLayout->addWidget(mcpSplitter, 1);
    tabs->addTab(mcpPage, tr("MCP"));

    auto* marketClient =
        new Nebula::Skills::MarketClient(m_runtime, this);
    auto* marketPage = new SkillMarketPage(
        marketClient, m_runtime, tabs);
    connect(
        marketPage, &SkillMarketPage::statusMessage,
        this, &AiExtensionsPage::statusMessage);
    tabs->addTab(marketPage, tr("Skill 市场"));

    auto* extensionMarket =
        new Nebula::Extensions::MarketClient(
            m_extensionRuntime, this);
    auto* extensionPage = new ExtensionMarketPage(
        m_extensionRuntime, extensionMarket, tabs);
    connect(
        extensionPage,
        &ExtensionMarketPage::statusMessage,
        this, &AiExtensionsPage::statusMessage);
    connect(
        extensionPage,
        &ExtensionMarketPage::openExtensionRequested,
        this, &AiExtensionsPage::openExtensionRequested);
    tabs->addTab(extensionPage, tr("插件市场"));

    connect(m_refreshButton, &QToolButton::clicked,
            this, &AiExtensionsPage::refresh);
    connect(m_importButton, &QPushButton::clicked, this, [this] {
        const QString directory = QFileDialog::getExistingDirectory(
            this, tr("选择 Skill 文件夹"));
        if (directory.isEmpty()) {
            return;
        }
        QString error;
        if (!m_runtime->installFromDirectory(directory, &error)) {
            QMessageBox::warning(
                this, tr("导入 Skill 失败"), error);
            return;
        }
        refreshSkillList();
        emit statusMessage(tr("Skill 已安装。"));
    });
    connect(m_removeButton, &QPushButton::clicked, this, [this] {
        QListWidgetItem* item = m_skillList->currentItem();
        if (!item) {
            return;
        }
        const QString id = item->data(Qt::UserRole).toString();
        const QString name = item->text();
        if (QMessageBox::question(
                this, tr("移除 Skill"),
                tr("确定移除用户安装的 Skill“%1”吗？").arg(name),
                QMessageBox::Yes | QMessageBox::No,
                QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        QString error;
        if (!m_runtime->removeSkill(id, &error)) {
            QMessageBox::warning(
                this, tr("移除 Skill 失败"), error);
            return;
        }
        refreshSkillList();
        emit statusMessage(tr("Skill 已移除。"));
    });
    connect(m_skillList, &QListWidget::currentItemChanged,
            this, [this](QListWidgetItem* current) {
                showSkill(current
                              ? current->data(Qt::UserRole).toString()
                              : QString());
            });
    connect(m_skillList, &QListWidget::itemChanged,
            this, [this](QListWidgetItem* item) {
                if (m_refreshing || !item) {
                    return;
                }
                QString error;
                if (!m_runtime->setEnabled(
                        item->data(Qt::UserRole).toString(),
                        item->checkState() == Qt::Checked,
                        &error)) {
                    QMessageBox::warning(
                        this, tr("更新 Skill 状态失败"), error);
                    refreshSkillList();
                }
            });
    connect(
        m_skillResourceCombo,
        QOverload<int>::of(&QComboBox::currentIndexChanged),
        this, [this](int index) {
            if (index < 0) {
                showSkillResource(QString());
                return;
            }
            showSkillResource(
                m_skillResourceCombo->itemData(index).toString());
        });
    connect(runtime, &Nebula::Skills::Runtime::skillsChanged,
            this, [this] { refreshSkillList(); });

    refreshSkillList();

    connect(m_mcpAddButton, &QPushButton::clicked,
            this, &AiExtensionsPage::addMcpServer);
    connect(m_mcpEditButton, &QPushButton::clicked,
            this, &AiExtensionsPage::editMcpServer);
    connect(m_mcpRemoveButton, &QPushButton::clicked,
            this, &AiExtensionsPage::removeMcpServer);
    connect(m_mcpConnectButton, &QPushButton::clicked,
            this, &AiExtensionsPage::connectMcpServer);
    connect(m_mcpCallButton, &QPushButton::clicked,
            this, &AiExtensionsPage::callMcpTool);
    connect(m_mcpPermissionButton, &QPushButton::clicked,
            this, &AiExtensionsPage::editMcpToolPermissions);
    connect(m_mcpList, &QListWidget::currentItemChanged,
            this, [this](QListWidgetItem* current) {
                showMcpServer(
                    current
                        ? current->data(Qt::UserRole).toString()
                        : QString());
            });
    connect(m_mcpList, &QListWidget::itemChanged,
            this, [this](QListWidgetItem* item) {
                if (m_refreshingMcp || !item) {
                    return;
                }
                QString error;
                if (!m_mcpRuntime->setEnabled(
                        item->data(Qt::UserRole).toString(),
                        item->checkState() == Qt::Checked,
                        &error)) {
                    QMessageBox::warning(
                        this, tr("更新 MCP Server 失败"), error);
                    refreshMcpServers();
                }
            });
    connect(
        m_mcpRuntime, &Nebula::Mcp::Runtime::serversChanged,
        this, &AiExtensionsPage::refreshMcpServers);
    connect(
        m_mcpRuntime,
        &Nebula::Mcp::Runtime::connectionStateChanged,
        this,
        [this](const QString& id) {
            refreshMcpServers();
            if (m_mcpList->currentItem()
                && m_mcpList->currentItem()
                       ->data(Qt::UserRole).toString() == id) {
                showMcpServer(id);
            }
        });
    connect(
        m_mcpRuntime, &Nebula::Mcp::Runtime::toolsChanged,
        this,
        [this](const QString& id) {
            if (m_mcpList->currentItem()
                && m_mcpList->currentItem()
                       ->data(Qt::UserRole).toString() == id) {
                showMcpServer(id);
            }
            updateMcpButtons();
        });
    connect(
        m_mcpRuntime,
        &Nebula::Mcp::Runtime::toolCallFinished,
        this,
        [this](
            const QString& serverId,
            const QString& toolName,
            const QString&,
            const Nebula::Mcp::ToolCallResult& result) {
            Q_UNUSED(serverId)
            if (result.success) {
                const QString output = QString::fromUtf8(
                    QJsonDocument(result.result)
                        .toJson(QJsonDocument::Indented))
                                           .left(16000);
                QMessageBox::information(
                    this, tr("MCP 工具调用完成"),
                    tr("%1\n\n%2").arg(toolName, output));
            } else {
                QMessageBox::warning(
                    this, tr("MCP 工具调用失败"),
                    result.error);
            }
        });

    refreshMcpServers();
}

void AiExtensionsPage::setWorkspaceSkillDirectories(
    const QStringList& directories)
{
    m_workspaceSkillDirectories = directories;
}

void AiExtensionsPage::refresh()
{
    if (m_extensionRuntime) {
        m_extensionRuntime->refresh();
    }
    QString error;
    if (!m_runtime->refresh(
            m_workspaceSkillDirectories, &error)
        && !error.isEmpty()) {
        m_statusLabel->setText(error);
    }
    refreshSkillList();
    refreshMcpServers();
}

void AiExtensionsPage::refreshSkillList()
{
    if (!m_runtime || m_refreshing) {
        return;
    }
    m_refreshing = true;
    const QString selectedId =
        m_skillList->currentItem()
        ? m_skillList->currentItem()
              ->data(Qt::UserRole).toString()
        : QString();
    m_skillList->clear();
    QListWidgetItem* selected = nullptr;
    for (const Nebula::Skills::Skill& skill :
         m_runtime->skills()) {
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  ·  %2")
                .arg(skill.name, sourceBadge(skill.source)),
            m_skillList);
        item->setData(Qt::UserRole, skill.id);
        item->setToolTip(skill.description);
        item->setFlags(
            item->flags()
            | Qt::ItemIsUserCheckable);
        item->setCheckState(
            skill.enabled ? Qt::Checked : Qt::Unchecked);
        if (skill.id == selectedId) {
            selected = item;
        }
    }
    const int count = m_runtime->skills().size();
    const int enabled = m_runtime->enabledSkills().size();
    m_statusLabel->setText(
        tr("%1 个 Skill · %2 个已启用 · 用户目录：%3")
            .arg(count)
            .arg(enabled)
            .arg(m_runtime->userDirectory()));
    m_refreshing = false;

    if (selected) {
        m_skillList->setCurrentItem(selected);
    } else if (m_skillList->count() > 0) {
        m_skillList->setCurrentRow(0);
    } else {
        showSkill(QString());
    }
    updateButtons();
}

void AiExtensionsPage::showSkill(const QString& id)
{
    const Nebula::Skills::Skill* skill =
        m_runtime ? m_runtime->find(id) : nullptr;
    if (!skill) {
        m_selectedSkillId.clear();
        {
            const QSignalBlocker blocker(m_skillResourceCombo);
            m_skillResourceCombo->clear();
        }
        m_skillResourcePreview->setPlainText(
            tr("没有可预览的 Skill 资源。"));
        m_details->setHtml(
            QStringLiteral("<p>%1</p>")
                .arg(tr("尚未安装 Skill。")));
        updateButtons();
        return;
    }
    m_selectedSkillId = id;
    QString permissions;
    for (const QString& permission : skill->permissions) {
        permissions += QStringLiteral("<li>%1</li>")
                           .arg(permission.toHtmlEscaped());
    }
    if (permissions.isEmpty()) {
        permissions = QStringLiteral("<li>%1</li>")
                          .arg(tr("无额外权限"));
    }
    QString instructions = skill->instructions.left(12000)
                               .toHtmlEscaped();
    instructions.replace(QLatin1Char('\n'),
                         QStringLiteral("<br>"));
    QString html =
        QStringLiteral(
            "<h2>%1</h2>"
            "<p><b>%2</b> · %3 · %4</p>"
            "<p>%5</p>"
            "<h3>%6</h3><ul>%7</ul>"
            "<h3>%8</h3>"
            "<p><code>%9</code></p>"
            "<h3>%10</h3>"
            "<div class=\"skill-instructions\">%11</div>")
            .arg(
                skill->name.toHtmlEscaped(),
                tr("版本 %1").arg(skill->version.toHtmlEscaped()),
                sourceBadge(skill->source),
                skill->publisher.toHtmlEscaped(),
                skill->description.toHtmlEscaped(),
                tr("权限"), permissions,
                tr("目录"), skill->directory.toHtmlEscaped(),
                tr("Skill 指令"), instructions);
    if (!skill->resources.isEmpty()) {
        html += QStringLiteral("<h3>%1</h3><ul>")
                    .arg(tr("参考资源"));
        for (const Nebula::Skills::SkillResource& resource :
             skill->resources) {
            const QString size =
                resource.size >= 1024
                ? tr("%1 KB").arg(
                      QString::number(resource.size / 1024.0, 'f', 1))
                : tr("%1 B").arg(resource.size);
            html += QStringLiteral(
                        "<li><code>%1</code> · %2 · %3</li>")
                        .arg(
                            resource.path.toHtmlEscaped(),
                            resource.title.toHtmlEscaped(),
                            size);
        }
        html += QStringLiteral("</ul>");
    }
    m_details->setHtml(html);
    {
        const QSignalBlocker blocker(m_skillResourceCombo);
        m_skillResourceCombo->clear();
        for (const Nebula::Skills::SkillResource& resource :
             skill->resources) {
            m_skillResourceCombo->addItem(
                tr("%1 · %2").arg(
                    resource.path, resource.title),
                resource.path);
        }
    }
    if (m_skillResourceCombo->count() > 0) {
        m_skillResourceCombo->setCurrentIndex(0);
        showSkillResource(
            m_skillResourceCombo->itemData(0).toString());
    } else {
        m_skillResourcePreview->setPlainText(
            tr("此 Skill 没有附带参考资源。"));
    }
    updateButtons();
}

void AiExtensionsPage::showSkillResource(const QString& path)
{
    if (path.isEmpty() || m_selectedSkillId.isEmpty()) {
        m_skillResourcePreview->setPlainText(
            tr("没有选择资源。"));
        return;
    }
    const Nebula::Skills::Skill* skill =
        m_runtime->find(m_selectedSkillId);
    if (!skill) {
        return;
    }
    const auto resource = std::find_if(
        skill->resources.cbegin(), skill->resources.cend(),
        [&path](const Nebula::Skills::SkillResource& item) {
            return item.path == path;
        });
    if (resource == skill->resources.cend()) {
        m_skillResourcePreview->setPlainText(
            tr("资源不存在。"));
        return;
    }
    if (!resource->text) {
        m_skillResourcePreview->setPlainText(
            tr("这是二进制资源，无法在文本预览中显示。\n\n%1")
                .arg(resource->path));
        return;
    }
    QString error;
    const QString content = m_runtime->readResource(
        m_selectedSkillId, path, 512 * 1024, &error);
    m_skillResourcePreview->setPlainText(
        error.isEmpty() ? content : error);
}

void AiExtensionsPage::updateButtons()
{
    const QListWidgetItem* item = m_skillList->currentItem();
    const Nebula::Skills::Skill* skill = item
        ? m_runtime->find(item->data(Qt::UserRole).toString())
        : nullptr;
    m_removeButton->setEnabled(skill && skill->removable);
    m_removeButton->setVisible(skill && skill->removable);
}

void AiExtensionsPage::refreshMcpServers()
{
    if (!m_mcpRuntime || m_refreshingMcp) {
        return;
    }
    m_refreshingMcp = true;
    const QString selectedId =
        m_mcpList->currentItem()
        ? m_mcpList->currentItem()
              ->data(Qt::UserRole).toString()
        : QString();
    m_mcpList->clear();
    QListWidgetItem* selected = nullptr;
    for (const Nebula::Mcp::ServerDefinition& server :
         m_mcpRuntime->servers()) {
        const Nebula::Mcp::ConnectionState state =
            m_mcpRuntime->connectionState(server.id);
        auto* item = new QListWidgetItem(
            tr("%1  ·  %2  ·  %3 个工具")
                .arg(
                    server.name,
                    Nebula::Mcp::Runtime::stateLabel(state))
                .arg(m_mcpRuntime->tools(server.id).size()),
            m_mcpList);
        item->setData(Qt::UserRole, server.id);
        item->setToolTip(
            QStringLiteral("%1\n%2").arg(
                server.command,
                server.arguments.join(QLatin1Char(' '))));
        item->setFlags(
            item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(
            server.enabled ? Qt::Checked : Qt::Unchecked);
        if (server.id == selectedId) {
            selected = item;
        }
    }
    m_refreshingMcp = false;
    if (selected) {
        m_mcpList->setCurrentItem(selected);
    } else if (m_mcpList->count() > 0) {
        m_mcpList->setCurrentRow(0);
    } else {
        showMcpServer(QString());
    }
    updateMcpButtons();
}

void AiExtensionsPage::showMcpServer(const QString& id)
{
    const Nebula::Mcp::ServerDefinition* server =
        m_mcpRuntime ? m_mcpRuntime->find(id) : nullptr;
    if (!server) {
        m_mcpDetails->setHtml(
            tr("<p>尚未添加 MCP Server。</p>"
               "<p>点击“添加 Server”配置本地 stdio 命令。"
               "程序不会在启动时自动运行它。</p>"));
        updateMcpButtons();
        return;
    }

    const Nebula::Mcp::ConnectionState state =
        m_mcpRuntime->connectionState(id);
    const QString error = m_mcpRuntime->connectionError(id);
    QString tools;
    for (const Nebula::Mcp::ToolDefinition& tool :
         m_mcpRuntime->tools(id)) {
        tools += QStringLiteral(
                     "<div class=\"mcp-tool\">"
                     "<h3>%1</h3><p>%2</p>"
                     "<p><code>%3</code> · %4</p></div>")
                     .arg(
                         tool.name.toHtmlEscaped(),
                         (tool.title.isEmpty()
                              ? tool.description
                              : QStringLiteral("%1 · %2")
                                    .arg(
                                        tool.title,
                                        tool.description))
                             .toHtmlEscaped(),
                         tool.readOnly
                             ? tr("只读工具")
                             : tr("可写或未知副作用"),
                         Nebula::Mcp::Runtime::permissionLabel(
                             m_mcpRuntime->toolPermission(
                                 id, tool.name)));
    }
    if (tools.isEmpty()) {
        tools = QStringLiteral("<p>%1</p>")
                    .arg(tr("连接成功后将在这里显示工具。"));
    }
    QString arguments = server->arguments.join(QLatin1Char(' '));
    if (arguments.isEmpty()) {
        arguments = tr("无");
    }
    m_mcpDetails->setHtml(
        QStringLiteral(
            "<h2>%1</h2>"
            "<p><b>%2</b> · %3</p>"
            "<p><b>ID</b> <code>%4</code></p>"
            "<p><b>启动命令</b> <code>%5 %6</code></p>"
            "<p><b>工作目录</b> <code>%7</code></p>"
            "<p><b>连接状态</b> %8</p>"
            "%9"
            "<h3>%10</h3>%11")
            .arg(
                server->name.toHtmlEscaped(),
                server->enabled ? tr("已启用") : tr("已停用"),
                Nebula::Mcp::Runtime::stateLabel(state),
                server->id.toHtmlEscaped(),
                server->command.toHtmlEscaped(),
                arguments.toHtmlEscaped(),
                (server->workingDirectory.isEmpty()
                     ? tr("使用程序默认目录")
                     : server->workingDirectory)
                    .toHtmlEscaped(),
                Nebula::Mcp::Runtime::stateLabel(state),
                error.isEmpty()
                    ? QString()
                    : QStringLiteral("<p><b>%1</b> %2</p>")
                          .arg(
                              tr("错误："),
                              error.toHtmlEscaped()),
                tr("可用工具"), tools));
    updateMcpButtons();
}

void AiExtensionsPage::updateMcpButtons()
{
    const QListWidgetItem* item = m_mcpList->currentItem();
    const Nebula::Mcp::ServerDefinition* server = item
        ? m_mcpRuntime->find(item->data(Qt::UserRole).toString())
        : nullptr;
    const bool connected = server
        && m_mcpRuntime->isConnected(server->id);
    const bool busy = server
        && m_mcpRuntime->connectionState(server->id)
            == Nebula::Mcp::ConnectionState::Starting;
    m_mcpEditButton->setEnabled(server && !connected && !busy);
    m_mcpRemoveButton->setEnabled(server && !connected && !busy);
    m_mcpConnectButton->setEnabled(server && !busy);
    m_mcpConnectButton->setText(
        connected ? tr("断开") : tr("连接"));
    m_mcpCallButton->setEnabled(
        connected
        && !m_mcpRuntime->tools(server->id).isEmpty());
    m_mcpPermissionButton->setEnabled(
        connected
        && !m_mcpRuntime->tools(server->id).isEmpty());
}

void AiExtensionsPage::addMcpServer()
{
    McpServerDialog dialog({}, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString error;
    if (!m_mcpRuntime->upsertServer(dialog.server(), &error)) {
        QMessageBox::warning(
            this, tr("添加 MCP Server 失败"), error);
        return;
    }
    emit statusMessage(tr("MCP Server 已保存。"));
}

void AiExtensionsPage::editMcpServer()
{
    QListWidgetItem* item = m_mcpList->currentItem();
    if (!item) {
        return;
    }
    const QString id = item->data(Qt::UserRole).toString();
    const Nebula::Mcp::ServerDefinition* server =
        m_mcpRuntime->find(id);
    if (!server) {
        return;
    }
    McpServerDialog dialog(*server, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QString error;
    if (!m_mcpRuntime->upsertServer(dialog.server(), &error)) {
        QMessageBox::warning(
            this, tr("更新 MCP Server 失败"), error);
        return;
    }
    emit statusMessage(tr("MCP Server 配置已更新。"));
}

void AiExtensionsPage::removeMcpServer()
{
    QListWidgetItem* item = m_mcpList->currentItem();
    if (!item) {
        return;
    }
    const QString id = item->data(Qt::UserRole).toString();
    const Nebula::Mcp::ServerDefinition* server =
        m_mcpRuntime->find(id);
    if (!server) {
        return;
    }
    if (QMessageBox::question(
            this, tr("移除 MCP Server"),
            tr("确定移除“%1”的配置吗？").arg(server->name),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!m_mcpRuntime->removeServer(id, &error)) {
        QMessageBox::warning(
            this, tr("移除 MCP Server 失败"), error);
        return;
    }
    emit statusMessage(tr("MCP Server 配置已移除。"));
}

void AiExtensionsPage::connectMcpServer()
{
    QListWidgetItem* item = m_mcpList->currentItem();
    if (!item) {
        return;
    }
    const QString id = item->data(Qt::UserRole).toString();
    const Nebula::Mcp::ServerDefinition* server =
        m_mcpRuntime->find(id);
    if (!server) {
        return;
    }
    if (m_mcpRuntime->isConnected(id)) {
        m_mcpRuntime->disconnectServer(id);
        emit statusMessage(tr("MCP Server 已断开。"));
        return;
    }
    if (!server->enabled) {
        QMessageBox::information(
            this, tr("MCP Server 已停用"),
            tr("请先勾选此 Server 以允许连接。"));
        return;
    }
    const QString command =
        QStringLiteral("%1 %2")
            .arg(
                server->command,
                server->arguments.join(QLatin1Char(' ')))
            .trimmed();
    if (QMessageBox::question(
            this, tr("启动 MCP Server"),
            tr("即将启动本地 MCP 进程：\n\n%1\n\n"
               "此进程将继承所选环境变量。是否继续？")
                .arg(command),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!m_mcpRuntime->connectServer(id, &error)) {
        QMessageBox::warning(
            this, tr("连接 MCP Server 失败"), error);
        return;
    }
    emit statusMessage(tr("正在连接 MCP Server…"));
}

void AiExtensionsPage::callMcpTool()
{
    QListWidgetItem* item = m_mcpList->currentItem();
    if (!item) {
        return;
    }
    const QString serverId = item->data(Qt::UserRole).toString();
    const QVector<Nebula::Mcp::ToolDefinition> tools =
        m_mcpRuntime->tools(serverId);
    if (!m_mcpRuntime->isConnected(serverId) || tools.isEmpty()) {
        return;
    }
    QStringList names;
    for (const Nebula::Mcp::ToolDefinition& tool : tools) {
        names.append(tool.name);
    }
    bool accepted = false;
    const QString toolName = QInputDialog::getItem(
        this, tr("调用 MCP 工具"), tr("选择工具"),
        names, 0, false, &accepted);
    if (!accepted || toolName.isEmpty()) {
        return;
    }
    const QString argumentsText = QInputDialog::getMultiLineText(
        this, tr("调用 MCP 工具"),
        tr("工具参数（JSON 对象）"),
        QStringLiteral("{}"), &accepted);
    if (!accepted) {
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(
        argumentsText.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        QMessageBox::warning(
            this, tr("参数格式无效"),
            parseError.error == QJsonParseError::NoError
                ? tr("MCP 工具参数必须是 JSON 对象。")
                : parseError.errorString());
        return;
    }
    QString error;
    if (m_mcpRuntime
            ->callTool(
                serverId, toolName, document.object(),
                30000, &error)
            .isEmpty()) {
        QMessageBox::warning(
            this, tr("无法调用 MCP 工具"), error);
        return;
    }
    emit statusMessage(
        tr("正在调用 MCP 工具：%1").arg(toolName));
}

void AiExtensionsPage::editMcpToolPermissions()
{
    QListWidgetItem* item = m_mcpList->currentItem();
    if (!item) {
        return;
    }
    const QString id = item->data(Qt::UserRole).toString();
    if (!m_mcpRuntime->isConnected(id)
        || m_mcpRuntime->tools(id).isEmpty()) {
        return;
    }
    McpToolPermissionDialog dialog(m_mcpRuntime, id, this);
    if (dialog.exec() == QDialog::Accepted) {
        showMcpServer(id);
        emit statusMessage(tr("MCP 工具权限已保存。"));
    }
}
