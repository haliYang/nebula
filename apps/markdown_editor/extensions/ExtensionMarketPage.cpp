#include "ExtensionMarketPage.h"

#include <nebula/extensions/ExtensionMarket.h>
#include <nebula/extensions/ExtensionRuntime.h>
#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QFileDialog>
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

QString permissionList(const QStringList& permissions)
{
    if (permissions.isEmpty()) {
        return QObject::tr("<li>未声明额外权限</li>");
    }
    QString result;
    for (const QString& permission : permissions) {
        result += QStringLiteral("<li>%1</li>")
                      .arg(permission.toHtmlEscaped());
    }
    return result;
}
} // namespace

ExtensionMarketPage::ExtensionMarketPage(
    Nebula::Extensions::Runtime* runtime,
    Nebula::Extensions::MarketClient* market,
    QWidget* parent)
    : QWidget(parent)
    , m_runtime(runtime)
    , m_market(market)
{
    setObjectName(QStringLiteral("ExtensionMarketPage"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 10, 0, 0);
    layout->setSpacing(8);

    auto* notice = new QLabel(
        tr("插件运行在隔离的 WebEngine 页面中，只能访问自身目录和声明的宿主能力。"
           "市场包必须通过 SHA-256 校验，安装后仍可在本地审核权限。"),
        this);
    notice->setObjectName(QStringLiteral("ExtensionMarketNotice"));
    notice->setWordWrap(true);
    layout->addWidget(notice);

    auto* sourceRow = new QHBoxLayout;
    m_url = new QLineEdit(this);
    m_url->setObjectName(QStringLiteral("ExtensionMarketUrl"));
    QSettings settings;
    m_url->setText(
        qEnvironmentVariable(
            "NEBULA_EXTENSION_MARKET_URL",
            settings.value(
                QStringLiteral("extensionMarket/catalogUrl"))
                .toString()));
    m_url->setPlaceholderText(
        QStringLiteral("https://example.com/extensions.json"));
    m_loadButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_arrow_sync_20_regular")),
        tr("加载市场"), this);
    m_loadButton->setObjectName(
        QStringLiteral("ExtensionMarketLoadButton"));
    m_importButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_folder_open_20_regular")),
        tr("导入本地"), this);
    m_importButton->setObjectName(
        QStringLiteral("ExtensionImportButton"));
    sourceRow->addWidget(m_url, 1);
    sourceRow->addWidget(m_loadButton);
    sourceRow->addWidget(m_importButton);
    layout->addLayout(sourceRow);

    auto* actionRow = new QHBoxLayout;
    m_installButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_arrow_download_20_regular")),
        tr("安装"), this);
    m_installButton->setObjectName(
        QStringLiteral("ExtensionInstallButton"));
    m_openButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_open_20_regular")),
        tr("打开"), this);
    m_openButton->setObjectName(
        QStringLiteral("ExtensionOpenButton"));
    m_removeButton = new QPushButton(
        themedIcon(QStringLiteral("ic_fluent_delete_20_regular")),
        tr("移除"), this);
    m_removeButton->setObjectName(
        QStringLiteral("ExtensionRemoveButton"));
    actionRow->addWidget(m_installButton);
    actionRow->addSpacing(8);
    actionRow->addWidget(m_openButton);
    actionRow->addWidget(m_removeButton);
    actionRow->addStretch(1);
    layout->addLayout(actionRow);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("ExtensionMarketStatus"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    m_list = new QListWidget(splitter);
    m_list->setObjectName(QStringLiteral("ExtensionMarketList"));
    m_list->setMinimumWidth(260);
    m_list->setAlternatingRowColors(false);
    m_details = new QTextBrowser(splitter);
    m_details->setObjectName(QStringLiteral("ExtensionMarketDetails"));
    m_details->setOpenExternalLinks(false);
    splitter->addWidget(m_list);
    splitter->addWidget(m_details);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({330, 650});
    layout->addWidget(splitter, 1);

    connect(
        m_loadButton, &QPushButton::clicked,
        this, &ExtensionMarketPage::loadCatalog);
    connect(
        m_importButton, &QPushButton::clicked,
        this, &ExtensionMarketPage::importDirectory);
    connect(
        m_installButton, &QPushButton::clicked,
        this, &ExtensionMarketPage::installSelected);
    connect(
        m_openButton, &QPushButton::clicked,
        this, &ExtensionMarketPage::openSelected);
    connect(
        m_removeButton, &QPushButton::clicked,
        this, &ExtensionMarketPage::removeSelected);
    connect(
        m_list, &QListWidget::currentItemChanged,
        this, [this](QListWidgetItem* current) {
            showEntry(
                current
                    ? current->data(Qt::UserRole).toString()
                    : QString());
        });
    connect(
        m_market,
        &Nebula::Extensions::MarketClient::catalogLoading,
        this, [this] {
            m_loadButton->setEnabled(false);
            m_status->setText(tr("正在加载扩展市场索引…"));
            updateButtons();
        });
    connect(
        m_market,
        &Nebula::Extensions::MarketClient::catalogLoaded,
        this,
        [this](const QString& name, const QVector<
                   Nebula::Extensions::MarketEntry>&) {
            m_status->setText(
                tr("%1 · %2 个扩展")
                    .arg(name)
                    .arg(m_market->entries().size()));
            refreshList();
            m_loadButton->setEnabled(true);
            emit statusMessage(tr("扩展市场已加载。"));
        });
    connect(
        m_market,
        &Nebula::Extensions::MarketClient::catalogFailed,
        this, [this](const QString& error) {
            m_loadButton->setEnabled(true);
            m_status->setText(error);
            updateButtons();
        });
    connect(
        m_market,
        &Nebula::Extensions::MarketClient::installStarted,
        this, [this](const QString&) {
            m_loadButton->setEnabled(false);
            m_status->setText(tr("正在下载并校验扩展包…"));
            updateButtons();
        });
    connect(
        m_market,
        &Nebula::Extensions::MarketClient::installFinished,
        this, [this](const QString& id) {
            m_loadButton->setEnabled(true);
            m_status->setText(tr("扩展已安装：%1").arg(id));
            refreshList();
            showEntry(id);
            emit statusMessage(tr("扩展已安装，可直接打开使用。"));
        });
    connect(
        m_market,
        &Nebula::Extensions::MarketClient::installFailed,
        this, [this](const QString&, const QString& error) {
            m_loadButton->setEnabled(true);
            m_status->setText(error);
            updateButtons();
            QMessageBox::warning(
                this, tr("安装扩展失败"), error);
        });
    connect(
        m_runtime,
        &Nebula::Extensions::Runtime::extensionsChanged,
        this, &ExtensionMarketPage::refreshList);

    QString error;
    m_runtime->refresh(&error);
    refreshList();
    if (!error.isEmpty()) {
        m_status->setText(error);
    }
}

void ExtensionMarketPage::refresh()
{
    QString error;
    m_runtime->refresh(&error);
    refreshList();
    if (!error.isEmpty()) {
        m_status->setText(error);
    }
}

void ExtensionMarketPage::loadCatalog()
{
    const QString text = m_url->text().trimmed();
    if (text.isEmpty()) {
        QMessageBox::information(
            this, tr("未配置扩展市场"),
            tr("请填写市场索引 URL，或设置 "
               "NEBULA_EXTENSION_MARKET_URL 环境变量。"));
        return;
    }
    const QUrl url = QUrl::fromUserInput(text);
    QSettings settings;
    settings.setValue(
        QStringLiteral("extensionMarket/catalogUrl"), text);
    m_market->loadCatalog(url);
}

void ExtensionMarketPage::importDirectory()
{
    const QString directory = QFileDialog::getExistingDirectory(
        this, tr("选择 Nebula 插件目录"));
    if (directory.isEmpty()) {
        return;
    }
    QString error;
    if (!m_runtime->installFromDirectory(directory, &error)) {
        QMessageBox::warning(
            this, tr("导入插件失败"), error);
        return;
    }
    refreshList();
    emit statusMessage(tr("插件已导入，可直接打开使用。"));
}

void ExtensionMarketPage::installSelected()
{
    QString id;
    const Nebula::Extensions::MarketEntry* entry = nullptr;
    if (!selectedMarketEntry(&id, &entry) || !entry) {
        return;
    }
    const Nebula::Extensions::Extension* installed =
        m_runtime->find(id);
    const bool update = installed
        && installed->source
            == Nebula::Extensions::Source::User
        && Nebula::Extensions::Runtime::compareVersions(
               entry->version, installed->version) > 0;
    if (installed && !update) {
        return;
    }
    if (QMessageBox::question(
            this,
            update ? tr("更新扩展") : tr("安装扩展"),
            tr("%1“%2” %3？\n\n发布者：%4\n权限：%5\nSHA-256：%6")
                .arg(
                    update ? tr("更新至") : tr("安装"),
                    entry->name,
                    entry->version,
                    entry->publisher.isEmpty()
                        ? tr("未注明") : entry->publisher,
                    entry->permissions.isEmpty()
                        ? tr("无额外权限")
                        : entry->permissions.join(
                              QStringLiteral(", ")),
                    entry->sha256),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    m_market->installExtension(id, update);
}

void ExtensionMarketPage::openSelected()
{
    const QListWidgetItem* item = m_list->currentItem();
    if (!item) {
        return;
    }
    const QString id = item->data(Qt::UserRole).toString();
    const Nebula::Extensions::Extension* extension =
        m_runtime->find(id);
    if (!extension || !extension->enabled) {
        return;
    }
    emit openExtensionRequested(id);
}

void ExtensionMarketPage::removeSelected()
{
    const QListWidgetItem* item = m_list->currentItem();
    if (!item) {
        return;
    }
    const QString id = item->data(Qt::UserRole).toString();
    const Nebula::Extensions::Extension* extension =
        m_runtime->find(id);
    if (!extension || !extension->removable) {
        return;
    }
    if (QMessageBox::question(
            this, tr("移除插件"),
            tr("确定移除插件“%1”吗？插件自己的本地数据不会删除。")
                .arg(extension->name),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No)
        != QMessageBox::Yes) {
        return;
    }
    QString error;
    if (!m_runtime->removeExtension(id, &error)) {
        QMessageBox::warning(
            this, tr("移除插件失败"), error);
        return;
    }
    refreshList();
    emit statusMessage(tr("插件已移除。"));
}

void ExtensionMarketPage::refreshList()
{
    if (!m_runtime || !m_market || m_refreshing) {
        return;
    }
    m_refreshing = true;
    const QString selectedId =
        m_list->currentItem()
        ? m_list->currentItem()
              ->data(Qt::UserRole).toString()
        : QString();
    m_list->clear();

    QStringList known;
    for (const Nebula::Extensions::MarketEntry& entry :
         m_market->entries()) {
        const Nebula::Extensions::Extension* installed =
            m_runtime->find(entry.id);
        QString state;
        if (installed) {
            if (installed->source
                    == Nebula::Extensions::Source::BuiltIn) {
                state = tr(" · 内置");
            } else if (
                Nebula::Extensions::Runtime::compareVersions(
                    entry.version, installed->version) > 0) {
                state = tr(" · 可更新至 %1").arg(entry.version);
            } else {
                state = tr(" · 已安装 %1")
                            .arg(installed->version);
            }
        }
        auto* item = new QListWidgetItem(
            tr("%1 %2%3")
                .arg(entry.name, entry.version, state),
            m_list);
        item->setData(Qt::UserRole, entry.id);
        item->setData(Qt::UserRole + 1, true);
        item->setToolTip(entry.description);
        known.append(entry.id);
    }
    for (const Nebula::Extensions::Extension& extension :
         m_runtime->extensions()) {
        if (known.contains(extension.id)) {
            continue;
        }
        auto* item = new QListWidgetItem(
            tr("%1 %2 · %3")
                .arg(
                    extension.name,
                    extension.version,
                    Nebula::Extensions::Runtime::sourceLabel(
                        extension.source)),
            m_list);
        item->setData(Qt::UserRole, extension.id);
        item->setData(Qt::UserRole + 1, false);
        item->setToolTip(extension.description);
    }
    m_refreshing = false;

    QListWidgetItem* selected = nullptr;
    for (int index = 0; index < m_list->count(); ++index) {
        QListWidgetItem* item = m_list->item(index);
        if (item->data(Qt::UserRole).toString() == selectedId) {
            selected = item;
            break;
        }
    }
    if (selected) {
        m_list->setCurrentItem(selected);
    } else if (m_list->count() > 0) {
        m_list->setCurrentRow(0);
    } else {
        showEntry(QString());
    }
    m_status->setText(
        tr("%1 个可用插件 · 用户目录：%2")
            .arg(m_runtime->extensions().size())
            .arg(m_runtime->userDirectory()));
    updateButtons();
}

void ExtensionMarketPage::showEntry(const QString& id)
{
    const Nebula::Extensions::Extension* installed =
        m_runtime->find(id);
    const Nebula::Extensions::MarketEntry* market =
        m_market->find(id);
    if (!installed && !market) {
        m_details->setHtml(
            tr("<p>没有可显示的插件。</p>"
               "<p>加载市场索引或导入本地插件目录后即可安装使用。</p>"));
        updateButtons();
        return;
    }

    const QString name =
        installed ? installed->name : market->name;
    const QString version =
        installed ? installed->version : market->version;
    const QString description =
        installed ? installed->description : market->description;
    const QString publisher =
        installed ? installed->publisher : market->publisher;
    const QStringList permissions =
        installed ? installed->permissions : market->permissions;
    QString html = QStringLiteral(
        "<h2>%1</h2>"
        "<p><b>%2</b> · %3</p>"
        "<p>%4</p>"
        "<h3>%5</h3><ul>%6</ul>")
        .arg(
            name.toHtmlEscaped(),
            tr("版本 %1").arg(version.toHtmlEscaped()),
            publisher.isEmpty()
                ? tr("未注明发布者")
                : publisher.toHtmlEscaped(),
            description.toHtmlEscaped(),
            tr("声明权限"),
            permissionList(permissions));
    if (installed) {
        html += QStringLiteral(
            "<h3>%1</h3>"
            "<p>%2</p>"
            "<p><code>%3</code></p>")
            .arg(
                tr("安装状态"),
                installed->enabled ? tr("已启用") : tr("已停用"),
                installed->directory.toHtmlEscaped());
    }
    if (market) {
        html += QStringLiteral(
            "<h3>%1</h3>"
            "<p><code>%2</code></p>"
            "<p>%3</p>")
            .arg(
                tr("市场来源"),
                market->sha256.toHtmlEscaped(),
                market->downloadUrl.toString().toHtmlEscaped());
    }
    html += tr(
        "<p>插件只能访问自身安装目录；文件保存、剪贴板写入和"
        "Markdown 插入都需要清单声明并由宿主处理。</p>");
    m_details->setHtml(html);
    updateButtons();
}

void ExtensionMarketPage::updateButtons()
{
    const QListWidgetItem* item = m_list->currentItem();
    const QString id = item
        ? item->data(Qt::UserRole).toString()
        : QString();
    const Nebula::Extensions::Extension* installed =
        m_runtime->find(id);
    const Nebula::Extensions::MarketEntry* market =
        m_market->find(id);
    const bool update = installed && market
        && installed->source
            == Nebula::Extensions::Source::User
        && Nebula::Extensions::Runtime::compareVersions(
               market->version, installed->version) > 0;
    const bool install = market && !installed;
    m_loadButton->setEnabled(
        !m_market->isCatalogLoading()
        && !m_market->isInstalling());
    m_installButton->setEnabled(
        (install || update)
        && !m_market->isCatalogLoading()
        && !m_market->isInstalling());
    m_installButton->setText(
        update ? tr("更新") : tr("安装"));
    m_openButton->setEnabled(
        installed && installed->enabled);
    m_removeButton->setEnabled(
        installed && installed->removable);
    m_removeButton->setVisible(
        installed && installed->removable);
}

bool ExtensionMarketPage::selectedMarketEntry(
    QString* id,
    const Nebula::Extensions::MarketEntry** entry) const
{
    const QListWidgetItem* item = m_list->currentItem();
    if (!item) {
        return false;
    }
    const QString value =
        item->data(Qt::UserRole).toString();
    const Nebula::Extensions::MarketEntry* found =
        m_market->find(value);
    if (!found) {
        return false;
    }
    if (id) {
        *id = value;
    }
    if (entry) {
        *entry = found;
    }
    return true;
}
