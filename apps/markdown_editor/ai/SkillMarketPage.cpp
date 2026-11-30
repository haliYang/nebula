#include "SkillMarketPage.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/skills/SkillMarket.h>
#include <nebula/skills/SkillRuntime.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QTextBrowser>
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

SkillMarketPage::SkillMarketPage(
    Nebula::Skills::MarketClient* market,
    Nebula::Skills::Runtime* runtime,
    QWidget* parent)
    : QWidget(parent)
    , m_market(market)
    , m_runtime(runtime)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 10, 0, 0);
    layout->setSpacing(8);

    auto* notice = new QLabel(
        tr("市场索引提供 Skill 下载地址和 SHA-256。安装仍由本地 "
           "Skill Runtime 校验包结构、路径和 ID；下载内容不会执行。"),
        this);
    notice->setObjectName(QStringLiteral("SkillMarketNotice"));
    notice->setWordWrap(true);
    layout->addWidget(notice);

    auto* sourceRow = new QHBoxLayout;
    m_url = new QLineEdit(this);
    m_url->setObjectName(QStringLiteral("SkillMarketUrl"));
    QSettings settings;
    m_url->setText(
        qEnvironmentVariable(
            "NEBULA_SKILL_MARKET_URL",
            settings.value(
                QStringLiteral("skillMarket/catalogUrl"))
                .toString()));
    m_url->setPlaceholderText(
        QStringLiteral("https://example.com/skill-market.json"));
    m_loadButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_arrow_sync_20_regular")),
        tr("加载市场"), this);
    m_loadButton->setObjectName(QStringLiteral("SkillMarketLoadButton"));
    m_installButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_arrow_download_20_regular")),
        tr("安装"), this);
    m_installButton->setObjectName(
        QStringLiteral("SkillMarketInstallButton"));
    sourceRow->addWidget(m_url, 1);
    sourceRow->addWidget(m_loadButton);
    sourceRow->addWidget(m_installButton);
    layout->addLayout(sourceRow);

    m_status = new QLabel(
        tr("输入静态市场索引地址后加载。"), this);
    m_status->setObjectName(QStringLiteral("SkillMarketStatus"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    m_list = new QListWidget(splitter);
    m_list->setObjectName(QStringLiteral("SkillMarketList"));
    m_list->setMinimumWidth(250);
    m_details = new QTextBrowser(splitter);
    m_details->setObjectName(QStringLiteral("SkillMarketDetails"));
    m_details->setOpenExternalLinks(false);
    splitter->addWidget(m_list);
    splitter->addWidget(m_details);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({320, 620});
    layout->addWidget(splitter, 1);

    connect(
        m_loadButton, &QPushButton::clicked,
        this, &SkillMarketPage::loadCatalog);
    connect(
        m_installButton, &QPushButton::clicked,
        this, &SkillMarketPage::installSelected);
    connect(
        m_list, &QListWidget::currentItemChanged,
        this, [this](QListWidgetItem* current) {
            showEntry(
                current
                    ? current->data(Qt::UserRole).toString()
                    : QString());
        });
    connect(
        m_market, &Nebula::Skills::MarketClient::catalogLoading,
        this, [this] {
            m_loadButton->setEnabled(false);
            m_installButton->setEnabled(false);
            m_status->setText(tr("正在加载市场索引…"));
        });
    connect(
        m_market, &Nebula::Skills::MarketClient::catalogLoaded,
        this,
        [this](
            const QString& name,
            const QVector<Nebula::Skills::MarketEntry>&) {
            m_status->setText(
                tr("%1 · %2 个 Skill")
                    .arg(name)
                    .arg(m_market->entries().size()));
            refreshCatalog();
            m_loadButton->setEnabled(true);
            emit statusMessage(tr("Skill 市场已加载。"));
        });
    connect(
        m_market, &Nebula::Skills::MarketClient::catalogFailed,
        this,
        [this](const QString& error) {
            m_status->setText(error);
            m_loadButton->setEnabled(true);
            updateButtons();
        });
    connect(
        m_market, &Nebula::Skills::MarketClient::installStarted,
        this,
        [this](const QString&) {
            m_loadButton->setEnabled(false);
            m_installButton->setEnabled(false);
            m_status->setText(tr("正在下载并校验 Skill…"));
        });
    connect(
        m_market, &Nebula::Skills::MarketClient::installFinished,
        this,
        [this](const QString& id) {
            m_loadButton->setEnabled(true);
            m_status->setText(tr("Skill 已安装：%1").arg(id));
            refreshCatalog();
            showEntry(id);
            emit statusMessage(tr("Skill 已从市场安装。"));
        });
    connect(
        m_market, &Nebula::Skills::MarketClient::installFailed,
        this,
        [this](const QString&, const QString& error) {
            m_loadButton->setEnabled(true);
            m_status->setText(error);
            updateButtons();
            QMessageBox::warning(
                this, tr("安装市场 Skill 失败"), error);
        });

    showEntry(QString());
    updateButtons();
}

void SkillMarketPage::loadCatalog()
{
    const QString text = m_url->text().trimmed();
    if (text.isEmpty()) {
        QMessageBox::information(
            this, tr("未配置市场"),
            tr("请填写市场索引 URL，或设置 "
               "NEBULA_SKILL_MARKET_URL 环境变量。"));
        return;
    }
    const QUrl url = QUrl::fromUserInput(text);
    QSettings settings;
    settings.setValue(
        QStringLiteral("skillMarket/catalogUrl"), text);
    m_market->loadCatalog(url);
}

void SkillMarketPage::installSelected()
{
    QListWidgetItem* item = m_list->currentItem();
    if (!item) {
        return;
    }
    const QString id = item->data(Qt::UserRole).toString();
    const Nebula::Skills::MarketEntry* entry = m_market->find(id);
    if (!entry) {
        return;
    }
    const Nebula::Skills::Skill* installed =
        m_runtime->find(id);
    const bool update = installed
        && installed->source == Nebula::Skills::Source::User
        && Nebula::Skills::Runtime::compareVersions(
               entry->version, installed->version) > 0;
    if (installed && !update) {
        return;
    }
    if (QMessageBox::question(
            this,
            update ? tr("更新市场 Skill") : tr("安装市场 Skill"),
            tr("%1“%2” %3？\n\n发布者：%4\nSHA-256：%5")
                .arg(
                    update ? tr("更新至") : tr("安装"),
                    entry->name,
                    entry->version,
                    entry->publisher.isEmpty()
                        ? tr("未注明") : entry->publisher,
                    entry->sha256),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }
    m_market->installSkill(id, update);
}

void SkillMarketPage::refreshCatalog()
{
    const QString selectedId =
        m_list->currentItem()
        ? m_list->currentItem()
              ->data(Qt::UserRole).toString()
        : QString();
    m_list->clear();
    QListWidgetItem* selected = nullptr;
    for (const Nebula::Skills::MarketEntry& entry :
         m_market->entries()) {
        const Nebula::Skills::Skill* installed =
            m_runtime->find(entry.id);
        QString installedState;
        if (!installed) {
            installedState.clear();
        } else if (
            installed->source == Nebula::Skills::Source::User
            && Nebula::Skills::Runtime::compareVersions(
                   entry.version, installed->version) > 0) {
            installedState = tr("  ·  可更新至 %1").arg(entry.version);
        } else if (installed->source
                   == Nebula::Skills::Source::User) {
            installedState = tr("  ·  已安装 %1").arg(installed->version);
        } else {
            installedState = tr("  ·  由%1提供")
                                 .arg(Nebula::Skills::Runtime::sourceLabel(
                                     installed->source));
        }
        auto* item = new QListWidgetItem(
            tr("%1 %2  ·  %3%4")
                .arg(
                    entry.name,
                    entry.version,
                    entry.publisher.isEmpty()
                        ? tr("未注明发布者") : entry.publisher,
                    installedState),
            m_list);
        item->setData(Qt::UserRole, entry.id);
        item->setToolTip(entry.description);
        if (entry.id == selectedId) {
            selected = item;
        }
    }
    if (selected) {
        m_list->setCurrentItem(selected);
    } else if (m_list->count() > 0) {
        m_list->setCurrentRow(0);
    } else {
        showEntry(QString());
    }
    updateButtons();
}

void SkillMarketPage::showEntry(const QString& id)
{
    const Nebula::Skills::MarketEntry* entry = m_market->find(id);
    if (!entry) {
        m_details->setHtml(
            tr("<p>市场尚未加载或没有可显示的 Skill。</p>"
               "<p>市场只提供索引和下载来源，安装与启用仍由本地管理。</p>"));
        updateButtons();
        return;
    }
    const Nebula::Skills::Skill* installed = m_runtime->find(id);
    const bool updateAvailable = installed
        && installed->source == Nebula::Skills::Source::User
        && Nebula::Skills::Runtime::compareVersions(
               entry->version, installed->version) > 0;
    QString permissions;
    for (const QString& permission : entry->permissions) {
        permissions += QStringLiteral("<li>%1</li>")
                           .arg(permission.toHtmlEscaped());
    }
    if (permissions.isEmpty()) {
        permissions = QStringLiteral("<li>%1</li>")
                          .arg(tr("未声明额外权限"));
    }
    m_details->setHtml(
        QStringLiteral(
            "<h2>%1</h2>"
            "<p><b>%2</b> · %3</p>"
            "<p>%4</p>"
            "<h3>%5</h3><ul>%6</ul>"
            "<h3>%7</h3>"
            "<p><code>%8</code></p>"
            "<p>%9</p>")
            .arg(
                entry->name.toHtmlEscaped(),
                tr("版本 %1").arg(
                    entry->version.toHtmlEscaped()),
                entry->publisher.toHtmlEscaped(),
                entry->description.toHtmlEscaped(),
                tr("声明权限"), permissions,
                tr("SHA-256"),
                entry->sha256.toHtmlEscaped(),
                updateAvailable
                    ? tr("市场提供较新版本。更新会保留 Skill ID 与启用状态，"
                         "复制失败时回滚旧版本。")
                    : (installed
                           ? tr("此 Skill 已安装或由更高优先级来源提供。")
                           : tr("安装后会进入用户 Skill 目录，并可在 Skills 页启用。"))));
    updateButtons();
}

void SkillMarketPage::updateButtons()
{
    QListWidgetItem* item = m_list->currentItem();
    const QString id = item
        ? item->data(Qt::UserRole).toString() : QString();
    const Nebula::Skills::MarketEntry* entry =
        m_market->find(id);
    const Nebula::Skills::Skill* installed =
        id.isEmpty() ? nullptr : m_runtime->find(id);
    const bool install = entry && !installed;
    const bool update = entry && installed
        && installed->source == Nebula::Skills::Source::User
        && Nebula::Skills::Runtime::compareVersions(
               entry->version, installed->version) > 0;
    m_loadButton->setEnabled(
        !m_market->isCatalogLoading() && !m_market->isInstalling());
    m_installButton->setEnabled(
        (install || update)
        && !m_market->isCatalogLoading()
        && !m_market->isInstalling());
    m_installButton->setText(update ? tr("更新") : tr("安装"));
}
