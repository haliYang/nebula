#include "EditorSettingsDialog.h"

#include "../ai/AiExtensionsPage.h"
#include "../update/UpdateService.h"
#include "../update/VersionManagerDialog.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/settings/widget/SettingsDialog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QAbstractButton>
#include <QCheckBox>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProgressBar>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

namespace {
constexpr int kPageKeyRole = Qt::UserRole + 10;
constexpr int kKeywordsRole = Qt::UserRole + 11;
constexpr int kHeadingRole = Qt::UserRole + 12;

QIcon mutedIcon(const QString& name)
{
    return Nebula::Icons::icon(
        name, 17,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#8B95A5"))));
}

QLabel* pageTitle(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsPageTitle"));
    return label;
}

QLabel* pageDescription(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("settingsPageDescription"));
    label->setWordWrap(true);
    return label;
}

QFrame* settingsCard(QWidget* parent)
{
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("EditorSettingsCard"));
    return card;
}

QString normalizedStateText(UpdateService* service)
{
    if (!service) {
        return EditorSettingsDialog::tr("更新服务不可用");
    }
    switch (service->state()) {
    case UpdateService::State::Idle:
        return EditorSettingsDialog::tr("点击“检查更新”获取最新版本。");
    case UpdateService::State::Checking:
        return EditorSettingsDialog::tr("正在检查更新...");
    case UpdateService::State::UpToDate:
        return EditorSettingsDialog::tr("当前已是最新版本。");
    case UpdateService::State::UpdateAvailable:
        return service->targetIsDowngrade()
            ? EditorSettingsDialog::tr("已选择回退版本 v%1，可下载回退包。")
                  .arg(service->targetVersion())
            : (service->targetIsReinstall()
                   ? EditorSettingsDialog::tr("已选择重新安装 v%1。")
                         .arg(service->targetVersion())
                   : EditorSettingsDialog::tr("发现新版本 v%1，可下载更新。")
                         .arg(service->targetVersion()));
    case UpdateService::State::Downloading:
        return EditorSettingsDialog::tr("正在下载版本包...");
    case UpdateService::State::ReadyToInstall:
        return EditorSettingsDialog::tr("版本包已校验，可保存文档并重启安装。");
    case UpdateService::State::Installing:
        return EditorSettingsDialog::tr("正在启动安装程序...");
    case UpdateService::State::Error:
        return EditorSettingsDialog::tr("检查或下载失败，请重试。");
    }
    return QString();
}
} // namespace

EditorSettingsDialog::EditorSettingsDialog(
    const AppConfig& config,
    UpdateService* updateService,
    Nebula::Skills::Runtime* skillRuntime,
    Nebula::Extensions::Runtime* extensionRuntime,
    Nebula::Mcp::Runtime* mcpRuntime,
    QWidget* parent)
    : QDialog(parent)
    , m_updateService(updateService)
{
    setObjectName(QStringLiteral("EditorSettingsDialog"));
    setWindowTitle(tr("设置 - Nebula Markdown Editor"));
    setAttribute(Qt::WA_DeleteOnClose);
    setModal(false);
    resize(1080, 760);
    setMinimumSize(900, 620);

    m_baseSettings = new SettingsDialog(config, this);
    m_baseSettings->hide();

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    auto* sidebar = new QFrame(this);
    sidebar->setObjectName(QStringLiteral("EditorSettingsSidebar"));
    sidebar->setFixedWidth(238);
    auto* sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(16, 16, 14, 14);
    sidebarLayout->setSpacing(10);

    m_searchEdit = new QLineEdit(sidebar);
    m_searchEdit->setObjectName(QStringLiteral("EditorSettingsSearch"));
    m_searchEdit->setPlaceholderText(tr("搜索设置..."));
    m_searchEdit->setClearButtonEnabled(true);
    sidebarLayout->addWidget(m_searchEdit);

    m_navigation = new QListWidget(sidebar);
    m_navigation->setObjectName(QStringLiteral("EditorSettingsNavigation"));
    m_navigation->setFrameShape(QFrame::NoFrame);
    m_navigation->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sidebarLayout->addWidget(m_navigation, 1);
    body->addWidget(sidebar);

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName(QStringLiteral("EditorSettingsPages"));
    body->addWidget(m_pages, 1);
    root->addLayout(body, 1);

    addNavigationHeading(tr("选项"));
    QWidget* appearancePage = createThemePage();
    QWidget* editorPage = m_baseSettings->takePage(2);
    QWidget* connectionPage = m_baseSettings->takePage(0);
    QWidget* conversationPage = createConversationPage(config);

    struct PageEntry {
        QString text;
        QString key;
        QString icon;
        QStringList keywords;
        QWidget* page;
    };
    const QVector<PageEntry> entries = {
        {tr("外观与主题"),
         QStringLiteral("appearance"),
         QStringLiteral("ic_fluent_color_20_regular"),
         {tr("主题"), tr("颜色"), tr("字体"), tr("背景"), tr("字体大小")},
         appearancePage},
        {tr("编辑器"),
         QStringLiteral("editor"),
         QStringLiteral("ic_fluent_code_20_regular"),
         {tr("Markdown"), tr("渲染"), tr("预览"), tr("WebEngine")},
         editorPage},
        {tr("AI 模型连接"),
         QStringLiteral("connection"),
         QStringLiteral("ic_fluent_settings_20_regular"),
         {tr("模型"), tr("接口"), tr("API Key"), tr("DeepSeek"), tr("Ollama")},
         connectionPage},
        {tr("AI 对话"),
         QStringLiteral("conversation"),
         QStringLiteral("ic_fluent_sparkle_20_regular"),
         {tr("提示词"), tr("温度"), tr("tokens"), tr("流式输出")},
         conversationPage}
    };
    for (const PageEntry& entry : entries) {
        QListWidgetItem* item = addNavigationItem(
            entry.text, entry.key, entry.icon, entry.keywords);
        item->setData(kPageKeyRole + 1, m_pages->count());
        m_pages->addWidget(entry.page);
    }

    addNavigationHeading(tr("核心功能"));
    QListWidgetItem* extensionsItem = addNavigationItem(
        tr("扩展与插件"),
        QStringLiteral("extensions"),
        QStringLiteral("ic_fluent_puzzle_piece_20_regular"),
        {tr("Skills"), tr("MCP"), tr("Web 插件"), tr("市场"), tr("安装")});
    extensionsItem->setData(
        kPageKeyRole + 1, m_pages->count());
    m_pages->addWidget(createExtensionsPage(
        skillRuntime, extensionRuntime, mcpRuntime));

    QListWidgetItem* updateItem = addNavigationItem(
        tr("更新与版本"),
        QStringLiteral("update"),
        QStringLiteral("ic_fluent_arrow_sync_20_regular"),
        {tr("检查更新"), tr("自动更新"), tr("回退"), tr("版本管理"), tr("重新安装")});
    updateItem->setData(kPageKeyRole + 1, m_pages->count());
    m_pages->addWidget(createUpdatePage());

    QListWidgetItem* aboutItem = addNavigationItem(
        tr("关于"),
        QStringLiteral("about"),
        QStringLiteral("ic_fluent_info_20_regular"),
        {tr("版本"), tr("Nebula"), tr("许可证"), tr("帮助")});
    aboutItem->setData(kPageKeyRole + 1, m_pages->count());
    m_pages->addWidget(createAboutPage());

    connect(m_navigation, &QListWidget::currentItemChanged,
            this, [this](QListWidgetItem* current) {
                if (!current || current->data(kHeadingRole).toBool()) {
                    return;
                }
                const QVariant pageIndex =
                    current->data(kPageKeyRole + 1);
                if (pageIndex.isValid()) {
                    m_pages->setCurrentIndex(pageIndex.toInt());
                }
            });
    connect(m_searchEdit, &QLineEdit::textChanged,
            this, &EditorSettingsDialog::applySearch);
    m_applyTimer = new QTimer(this);
    m_applyTimer->setSingleShot(true);
    m_applyTimer->setInterval(250);
    connect(m_applyTimer, &QTimer::timeout,
            this, &EditorSettingsDialog::emitSettingsChanged);
    connect(m_baseSettings, &SettingsDialog::configChanged,
            this, [this] {
                scheduleSettingsChanged();
            });
    connect(m_systemPrompt, &QPlainTextEdit::textChanged,
            this, &EditorSettingsDialog::scheduleSettingsChanged);
    connect(m_stream, &QCheckBox::toggled,
            this, [this](bool) { emitSettingsChanged(); });
    connect(m_temperature,
            QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double) { emitSettingsChanged(); });
    connect(m_maxTokens,
            QOverload<int>::of(&QSpinBox::valueChanged),
            this, [this](int) { emitSettingsChanged(); });
    connect(
        DesignThemeManager::instance(),
        &DesignThemeManager::themeChanged,
        this, [this](const QString&) {
            refreshThemeButtons();
            if (m_baseSettings) {
                m_baseSettings->refreshAppearance();
            }
        });
    if (m_updateService) {
        connect(m_updateService, &UpdateService::stateChanged,
                this, [this](UpdateService::State) {
                    refreshUpdateState();
                });
        connect(m_updateService, &UpdateService::downloadProgress,
                this, [this](qint64 received, qint64 total) {
                    if (m_updateProgress) {
                        m_updateProgress->setRange(0, 100);
                        m_updateProgress->setValue(
                            total > 0
                            ? static_cast<int>(received * 100 / total)
                            : 0);
                    }
                });
        connect(m_updateService, &UpdateService::upToDate,
                this, [this](const QString&, const QString&, bool) {
                    refreshUpdateState();
                });
        connect(m_updateService, &UpdateService::updateAvailable,
                this, [this](const QString&, qint64, const QString&, bool) {
                    refreshUpdateState();
                });
        connect(m_updateService, &UpdateService::errorOccurred,
                this, [this](const QString&, bool) {
                    refreshUpdateState();
                });
    }

    QListWidgetItem* firstPage = m_navigation->item(1);
    if (firstPage) {
        m_navigation->setCurrentItem(firstPage);
    }
    refreshThemeButtons();
    refreshUpdateState();
}

AppConfig EditorSettingsDialog::config() const
{
    AppConfig result = m_baseSettings
        ? m_baseSettings->config() : AppConfig();
    if (m_systemPrompt) {
        result.systemPrompt = m_systemPrompt->toPlainText();
    }
    if (m_stream) {
        result.stream = m_stream->isChecked();
    }
    if (m_temperature) {
        result.temperature = m_temperature->value();
    }
    if (m_maxTokens) {
        result.maxTokens = m_maxTokens->value();
    }
    return result;
}

void EditorSettingsDialog::scheduleSettingsChanged()
{
    if (m_applyTimer) {
        m_applyTimer->start();
    }
}

void EditorSettingsDialog::emitSettingsChanged()
{
    if (m_applyTimer) {
        m_applyTimer->stop();
    }
    emit settingsChanged(config());
}

void EditorSettingsDialog::closeEvent(QCloseEvent* event)
{
    if (m_applyTimer && m_applyTimer->isActive()) {
        emitSettingsChanged();
    }
    QDialog::closeEvent(event);
}

QListWidgetItem* EditorSettingsDialog::addNavigationItem(
    const QString& text,
    const QString& key,
    const QString& iconName,
    const QStringList& keywords)
{
    auto* item = new QListWidgetItem(
        mutedIcon(iconName), text, m_navigation);
    item->setData(kPageKeyRole, key);
    item->setData(kKeywordsRole, keywords.join(QLatin1Char(' ')));
    item->setData(kHeadingRole, false);
    item->setSizeHint(QSize(0, 38));
    return item;
}

void EditorSettingsDialog::addNavigationHeading(const QString& text)
{
    auto* item = new QListWidgetItem(text, m_navigation);
    item->setData(kHeadingRole, true);
    item->setFlags(Qt::NoItemFlags);
    item->setForeground(
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextFaint"),
            QColor(QStringLiteral("#8B95A5"))));
    QFont font = item->font();
    font.setPointSizeF(qMax(8.0, font.pointSizeF() - 1.0));
    font.setBold(true);
    item->setFont(font);
    item->setSizeHint(QSize(0, 30));
}

void EditorSettingsDialog::applySearch(const QString& query)
{
    const QString needle = query.trimmed();
    QListWidgetItem* firstVisible = nullptr;
    for (int row = 0; row < m_navigation->count(); ++row) {
        QListWidgetItem* item = m_navigation->item(row);
        if (item->data(kHeadingRole).toBool()) {
            item->setHidden(!needle.isEmpty());
            continue;
        }
        const bool matches = needle.isEmpty()
            || item->text().contains(needle, Qt::CaseInsensitive)
            || item->data(kKeywordsRole).toString().contains(
                needle, Qt::CaseInsensitive);
        item->setHidden(!matches);
        if (matches && !firstVisible) {
            firstVisible = item;
        }
    }
    if (firstVisible
        && (!m_navigation->currentItem()
            || m_navigation->currentItem()->isHidden())) {
        m_navigation->setCurrentItem(firstVisible);
    }
}

void EditorSettingsDialog::showPage(const QString& key)
{
    for (int row = 0; row < m_navigation->count(); ++row) {
        QListWidgetItem* item = m_navigation->item(row);
        if (item->data(kPageKeyRole).toString() == key) {
            m_searchEdit->clear();
            m_navigation->setCurrentItem(item);
            return;
        }
    }
}

QWidget* EditorSettingsDialog::createThemePage()
{
    QWidget* page = m_baseSettings->takePage(3);
    QWidget* host = page;
    if (auto* scroll = qobject_cast<QScrollArea*>(page)) {
        host = scroll->widget();
    }
    QVBoxLayout* layout = host
        ? qobject_cast<QVBoxLayout*>(host->layout()) : nullptr;
    if (!layout) {
        return page;
    }
    auto* group = new QGroupBox(tr("界面主题"), host);
    group->setObjectName(QStringLiteral("settingsGroup"));
    auto* grid = new QGridLayout(group);
    grid->setContentsMargins(16, 12, 16, 16);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(10);
    const QVector<UiThemeDefinition> themes =
        DesignThemeManager::instance()->themes();
    for (int index = 0; index < themes.size(); ++index) {
        const UiThemeDefinition& theme = themes.at(index);
        auto* button = new QPushButton(group);
        button->setObjectName(QStringLiteral("EditorThemeCard"));
        button->setCheckable(true);
        const QString summary = button->fontMetrics().elidedText(
            theme.description, Qt::ElideRight, 230);
        button->setText(
            tr("%1\n%2").arg(theme.name, summary));
        button->setToolTip(tr("切换到主题：%1").arg(theme.name));
        button->setMinimumHeight(68);
        button->setSizePolicy(
            QSizePolicy::Expanding, QSizePolicy::Preferred);
        connect(button, &QPushButton::clicked, this,
                [this, themeId = theme.id] {
                    refreshThemeButtons(themeId);
                    emit themeRequested(themeId);
                });
        m_themeButtons.insert(theme.id, button);
        grid->addWidget(button, index / 2, index % 2);
    }
    layout->insertWidget(0, group);
    return page;
}

void EditorSettingsDialog::refreshThemeButtons()
{
    refreshThemeButtons(
        DesignThemeManager::instance()->currentThemeId());
}

void EditorSettingsDialog::refreshThemeButtons(
    const QString& selectedThemeId)
{
    for (auto it = m_themeButtons.constBegin();
         it != m_themeButtons.constEnd(); ++it) {
        it.value()->setChecked(it.key() == selectedThemeId);
    }
}

QWidget* EditorSettingsDialog::createExtensionsPage(
    Nebula::Skills::Runtime* skillRuntime,
    Nebula::Extensions::Runtime* extensionRuntime,
    Nebula::Mcp::Runtime* mcpRuntime)
{
    m_extensionsPage = new AiExtensionsPage(
        skillRuntime, extensionRuntime, mcpRuntime, m_pages);
    m_extensionsPage->setObjectName(
        QStringLiteral("EditorSettingsExtensionsPage"));
    connect(m_extensionsPage, &AiExtensionsPage::statusMessage,
            this, [this](const QString& message) {
                emit statusMessage(message, 2500);
            });
    connect(
        m_extensionsPage, &AiExtensionsPage::openExtensionRequested,
        this, [this](const QString& id) {
            if (m_applyTimer && m_applyTimer->isActive()) {
                emitSettingsChanged();
            }
            emit extensionOpenRequested(id);
            QDialog::done(QDialog::Accepted);
        });
    return m_extensionsPage;
}

QWidget* EditorSettingsDialog::createUpdatePage()
{
    auto* page = new QWidget(m_pages);
    page->setObjectName(QStringLiteral("settingsPageHost"));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(32, 26, 32, 26);
    layout->setSpacing(14);
    layout->addWidget(pageTitle(tr("更新与版本"), page));
    layout->addWidget(pageDescription(
        tr("检查新版本、下载安装包，或切换、重新安装和回退到其他正式版本。"),
        page));

    QFrame* updateCard = settingsCard(page);
    auto* updateLayout = new QVBoxLayout(updateCard);
    updateLayout->setContentsMargins(18, 16, 18, 16);
    updateLayout->setSpacing(10);
    auto* updateHeader = new QHBoxLayout;
    auto* versionColumn = new QVBoxLayout;
    versionColumn->setSpacing(3);
    m_updateVersion = new QLabel(
        tr("当前版本 %1").arg(
            m_updateService
                ? m_updateService->currentVersion()
                : QCoreApplication::applicationVersion()),
        updateCard);
    m_updateVersion->setObjectName(QStringLiteral("EditorSettingsCardTitle"));
    m_updateStatus = new QLabel(
        normalizedStateText(m_updateService), updateCard);
    m_updateStatus->setObjectName(QStringLiteral("mutedText"));
    m_updateStatus->setWordWrap(true);
    versionColumn->addWidget(m_updateVersion);
    versionColumn->addWidget(m_updateStatus);
    updateHeader->addLayout(versionColumn, 1);
    m_updateAction = new QPushButton(tr("检查更新"), updateCard);
    m_updateAction->setObjectName(QStringLiteral("secondaryButton"));
    connect(m_updateAction, &QPushButton::clicked,
            this, [this] {
                if (!m_updateService) {
                    return;
                }
                switch (m_updateService->state()) {
                case UpdateService::State::Idle:
                case UpdateService::State::UpToDate:
                case UpdateService::State::Error:
                    m_updateService->checkForUpdates(true, false);
                    break;
                case UpdateService::State::UpdateAvailable: {
                    QString error;
                    if (!m_updateService
                             ->installDirectoryWritable(&error)) {
                        emit statusMessage(error, 5000);
                        return;
                    }
                    m_updateService->downloadUpdate(true);
                    break;
                }
                case UpdateService::State::Downloading:
                    m_updateService->cancelDownload();
                    break;
                case UpdateService::State::ReadyToInstall:
                    emit updateInstallRequested();
                    break;
                case UpdateService::State::Checking:
                case UpdateService::State::Installing:
                    break;
                }
            });
    updateHeader->addWidget(m_updateAction);
    updateLayout->addLayout(updateHeader);
    m_updateProgress = new QProgressBar(updateCard);
    m_updateProgress->setObjectName(
        QStringLiteral("EditorSettingsUpdateProgress"));
    m_updateProgress->setRange(0, 100);
    m_updateProgress->setTextVisible(false);
    updateLayout->addWidget(m_updateProgress);
    layout->addWidget(updateCard);

    auto* versionsGroup = new QGroupBox(
        tr("版本管理与回退"), page);
    versionsGroup->setObjectName(QStringLiteral("settingsGroup"));
    auto* versionsLayout = new QVBoxLayout(versionsGroup);
    versionsLayout->setContentsMargins(14, 12, 14, 14);
    m_versionManager = new VersionManagerDialog(
        m_updateService, versionsGroup);
    m_versionManager->setObjectName(
        QStringLiteral("VersionManagerDialog"));
    m_versionManager->setEmbeddedMode(true);
    m_versionManager->setMinimumHeight(310);
    versionsLayout->addWidget(m_versionManager);
    layout->addWidget(versionsGroup, 1);
    return page;
}

void EditorSettingsDialog::refreshUpdateState()
{
    if (!m_updateStatus || !m_updateAction) {
        return;
    }
    m_updateStatus->setText(normalizedStateText(m_updateService));
    bool progressVisible = false;
    bool enabled = m_updateService != nullptr;
    QString actionText = tr("检查更新");
    if (m_updateService) {
        switch (m_updateService->state()) {
        case UpdateService::State::Idle:
        case UpdateService::State::UpToDate:
        case UpdateService::State::Error:
            break;
        case UpdateService::State::Checking:
            actionText = tr("正在检查...");
            enabled = false;
            break;
        case UpdateService::State::UpdateAvailable:
            actionText = m_updateService->targetIsDowngrade()
                ? tr("下载回退包")
                : (m_updateService->targetIsReinstall()
                       ? tr("重新安装")
                       : tr("下载更新"));
            break;
        case UpdateService::State::Downloading:
            actionText = tr("取消下载");
            progressVisible = true;
            break;
        case UpdateService::State::ReadyToInstall:
            actionText = tr("重启并安装");
            break;
        case UpdateService::State::Installing:
            actionText = tr("正在安装...");
            enabled = false;
            break;
        }
    }
    m_updateAction->setText(actionText);
    m_updateAction->setEnabled(enabled);
    m_updateProgress->setVisible(progressVisible);
}

QWidget* EditorSettingsDialog::createConversationPage(
    const AppConfig& config)
{
    auto* page = new QWidget(m_pages);
    page->setObjectName(QStringLiteral("settingsPageHost"));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(32, 26, 32, 26);
    layout->setSpacing(14);
    layout->addWidget(pageTitle(tr("AI 对话"), page));
    layout->addWidget(pageDescription(
        tr("定义助手的默认行为，以及每次请求使用的生成参数。"), page));

    auto* promptGroup = new QGroupBox(tr("系统提示词"), page);
    promptGroup->setObjectName(QStringLiteral("settingsGroup"));
    auto* promptLayout = new QVBoxLayout(promptGroup);
    promptLayout->setContentsMargins(16, 12, 16, 16);
    m_systemPrompt = new QPlainTextEdit(promptGroup);
    m_systemPrompt->setObjectName(
        QStringLiteral("EditorSettingsSystemPrompt"));
    m_systemPrompt->setPlaceholderText(
        tr("定义助手的行为、语言和输出约束"));
    m_systemPrompt->setMinimumHeight(200);
    m_systemPrompt->setPlainText(config.systemPrompt);
    promptLayout->addWidget(m_systemPrompt);
    layout->addWidget(promptGroup, 1);

    auto* behaviorGroup = new QGroupBox(tr("生成参数"), page);
    behaviorGroup->setObjectName(QStringLiteral("settingsGroup"));
    auto* form = new QFormLayout(behaviorGroup);
    form->setContentsMargins(16, 12, 16, 16);
    form->setHorizontalSpacing(18);
    form->setVerticalSpacing(12);
    m_stream = new QCheckBox(tr("流式输出"), behaviorGroup);
    m_stream->setChecked(config.stream);
    form->addRow(tr("输出方式"), m_stream);

    m_temperature = new QDoubleSpinBox(behaviorGroup);
    m_temperature->setRange(0.0, 2.0);
    m_temperature->setSingleStep(0.1);
    m_temperature->setDecimals(1);
    m_temperature->setValue(config.temperature);
    form->addRow(tr("温度"), m_temperature);

    m_maxTokens = new QSpinBox(behaviorGroup);
    m_maxTokens->setRange(256, 32768);
    m_maxTokens->setSingleStep(512);
    m_maxTokens->setValue(config.maxTokens);
    form->addRow(tr("最大输出 tokens"), m_maxTokens);
    layout->addWidget(behaviorGroup);
    layout->addStretch(1);
    return page;
}

QWidget* EditorSettingsDialog::createAboutPage()
{
    auto* page = new QWidget(m_pages);
    page->setObjectName(QStringLiteral("settingsPageHost"));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(32, 26, 32, 26);
    layout->setSpacing(14);
    layout->addWidget(pageTitle(tr("关于 Nebula"), page));
    layout->addWidget(pageDescription(
        tr("Nebula Markdown Editor · 本地优先的多标签 Markdown 写作工具。"),
        page));

    QFrame* card = settingsCard(page);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(18, 16, 18, 16);
    cardLayout->setSpacing(8);
    auto* name = new QLabel(
        tr("Nebula Markdown Editor"), card);
    name->setObjectName(QStringLiteral("EditorSettingsCardTitle"));
    auto* version = new QLabel(
        tr("版本 %1").arg(
            QCoreApplication::applicationVersion()), card);
    auto* description = pageDescription(
        tr("支持源码、实时预览、分屏和所见即所得四种编辑布局，"
           "并提供知识库、AI 对话、扩展、公式、Mermaid 与版本管理。"),
        card);
    cardLayout->addWidget(name);
    cardLayout->addWidget(version);
    cardLayout->addWidget(description);
    layout->addWidget(card);
    layout->addStretch(1);
    return page;
}
