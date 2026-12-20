#include "VersionManagerDialog.h"

#include "UpdateService.h"

#include <QDateTime>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace {
QString formattedSize(qint64 bytes)
{
    constexpr qint64 kKiB = 1024;
    constexpr qint64 kMiB = kKiB * 1024;
    constexpr qint64 kGiB = kMiB * 1024;
    if (bytes < kKiB) {
        return VersionManagerDialog::tr("%1 B").arg(bytes);
    }
    qint64 divisor = kKiB;
    const char* unit = "KB";
    if (bytes >= kGiB) {
        divisor = kGiB;
        unit = "GB";
    } else if (bytes >= kMiB) {
        divisor = kMiB;
        unit = "MB";
    }
    const qreal value = static_cast<qreal>(bytes) / divisor;
    return VersionManagerDialog::tr("%1 %2")
        .arg(QString::number(value, 'f', value >= 100.0 ? 0 : 1),
             QString::fromLatin1(unit));
}
}

VersionManagerDialog::VersionManagerDialog(
    UpdateService* service, QWidget* parent)
    : QDialog(parent)
    , m_service(service)
{
    setObjectName(QStringLiteral("VersionManagerDialog"));
    setWindowTitle(tr("版本管理"));
    setModal(false);
    setMinimumSize(560, 430);
    setAttribute(Qt::WA_DeleteOnClose);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(12);

    auto* title = new QLabel(tr("版本管理与回退"), this);
    title->setObjectName(QStringLiteral("VersionManagerTitle"));
    title->setObjectName(QStringLiteral("VersionManagerTitle"));
    QFont titleFont = title->font();
    titleFont.setPointSize(titleFont.pointSize() + 3);
    titleFont.setBold(true);
    title->setFont(titleFont);
    layout->addWidget(title);

    m_currentLabel = new QLabel(
        tr("当前版本：%1").arg(service->currentVersion()),
        this);
    m_currentLabel->setObjectName(
        QStringLiteral("VersionManagerCurrent"));
    layout->addWidget(m_currentLabel);

    auto* description = new QLabel(
        tr("可选择正式版本进行升级、重新安装或回退。文档、设置和用户扩展位于用户数据目录，不会因版本切换被删除。"),
        this);
    description->setObjectName(
        QStringLiteral("VersionManagerDescription"));
    description->setWordWrap(true);
    layout->addWidget(description);

    m_versionList = new QListWidget(this);
    m_versionList->setObjectName(
        QStringLiteral("VersionManagerList"));
    m_versionList->setAlternatingRowColors(true);
    m_versionList->setSelectionMode(
        QAbstractItemView::SingleSelection);
    connect(m_versionList,
            &QListWidget::currentItemChanged,
            this,
            &VersionManagerDialog::updateSelection);
    layout->addWidget(m_versionList, 1);

    m_statusLabel = new QLabel(this);
    m_statusLabel->setObjectName(
        QStringLiteral("VersionManagerStatus"));
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    auto* actions = new QHBoxLayout;
    m_retryButton = new QPushButton(
        tr("刷新版本列表"), this);
    m_retryButton->setObjectName(
        QStringLiteral("VersionManagerRetry"));
    m_retryButton->show();
    connect(m_retryButton, &QPushButton::clicked,
            this, &VersionManagerDialog::loadReleases);
    actions->addWidget(m_retryButton);
    actions->addStretch(1);

    auto* closeButton =
        new QPushButton(tr("关闭"), this);
    closeButton->setObjectName(
        QStringLiteral("VersionManagerClose"));
    connect(closeButton, &QPushButton::clicked,
            this, &QDialog::reject);
    actions->addWidget(closeButton);

    m_applyButton = new QPushButton(
        tr("选择版本"), this);
    m_applyButton->setObjectName(
        QStringLiteral("VersionManagerApply"));
    m_applyButton->setDefault(true);
    m_applyButton->setEnabled(false);
    connect(m_applyButton, &QPushButton::clicked,
            this, &VersionManagerDialog::applySelectedVersion);
    actions->addWidget(m_applyButton);
    layout->addLayout(actions);

    connect(m_service, &UpdateService::versionListLoading,
            this, [this](bool) {
                m_statusLabel->setText(
                    tr("正在读取可用版本..."));
                m_retryButton->hide();
                m_versionList->clear();
                m_applyButton->setEnabled(false);
            });
    connect(m_service, &UpdateService::versionListReady,
            this, [this](int) {
                populateReleases();
            });
    connect(m_service, &UpdateService::versionListError,
            this, [this](const QString& message) {
                m_statusLabel->setText(message);
                m_versionList->clear();
                m_retryButton->show();
                m_applyButton->setEnabled(false);
            });

    if (m_service->versionListState()
        == UpdateService::VersionListState::Ready) {
        populateReleases();
    } else {
        QTimer::singleShot(0, this,
                           &VersionManagerDialog::loadReleases);
    }
}

void VersionManagerDialog::setEmbeddedMode(bool embedded)
{
    if (!embedded) {
        return;
    }
    setAttribute(Qt::WA_DeleteOnClose, false);
    setWindowFlags(Qt::Widget);
    setModal(false);
    setMinimumSize(0, 0);
    setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Expanding);
    setProperty("embedded", true);
    if (QWidget* title = findChild<QWidget*>(
            QStringLiteral("VersionManagerTitle"))) {
        title->hide();
    }
    if (QWidget* close = findChild<QWidget*>(
            QStringLiteral("VersionManagerClose"))) {
        close->hide();
    }
    if (QLayout* content = layout()) {
        content->setContentsMargins(0, 0, 0, 0);
    }
}

void VersionManagerDialog::loadReleases()
{
    if (m_service->versionListState()
        == UpdateService::VersionListState::Loading) {
        return;
    }
    m_service->fetchReleases(true);
}

void VersionManagerDialog::populateReleases()
{
    m_versionList->clear();
    const QVector<UpdateService::ReleaseInfo> releases =
        m_service->releases();
    QListWidgetItem* currentItem = nullptr;
    for (const UpdateService::ReleaseInfo& release :
         releases) {
        QString stateText;
        const int comparison =
            UpdateService::compareVersions(
                release.version,
                m_service->currentVersion());
        if (comparison > 0) {
            stateText = tr("可升级");
        } else if (comparison < 0) {
            stateText = tr("可回退");
        } else {
            stateText = tr("当前版本");
        }
        QString date;
        const QDateTime published =
            QDateTime::fromString(
                release.publishedAt, Qt::ISODate);
        if (published.isValid()) {
            date = published.toLocalTime().toString(
                QStringLiteral("yyyy-MM-dd"));
        }
        auto* item = new QListWidgetItem(
            tr("v%1    %2    %3    %4")
                .arg(release.version,
                     stateText,
                     formattedSize(release.assetSize),
                     date),
            m_versionList);
        item->setData(Qt::UserRole, release.version);
        item->setData(Qt::UserRole + 1, release.releaseUrl);
        item->setToolTip(
            tr("Nebula v%1\n%2\n点击选择此版本")
                .arg(release.version, stateText));
        if (comparison == 0) {
            currentItem = item;
        }
    }
    m_retryButton->show();
    if (!releases.isEmpty()) {
        m_statusLabel->setText(
            tr("共找到 %1 个可安装的正式版本。")
                .arg(releases.size()));
        m_versionList->setCurrentItem(
            currentItem ? currentItem
                        : m_versionList->item(0));
    } else {
        m_statusLabel->setText(
            tr("没有找到可安装的版本。"));
        m_applyButton->setEnabled(false);
    }
}

void VersionManagerDialog::updateSelection(
    QListWidgetItem* current,
    QListWidgetItem*)
{
    if (!current) {
        m_applyButton->setEnabled(false);
        return;
    }
    const QString version =
        current->data(Qt::UserRole).toString();
    const int comparison =
        UpdateService::compareVersions(
            version, m_service->currentVersion());
    if (comparison > 0) {
        m_applyButton->setText(
            tr("更新到 v%1").arg(version));
        m_statusLabel->setText(
            tr("将升级到 v%1。切换前会保存当前文档，并保留用户数据。")
                .arg(version));
    } else if (comparison < 0) {
        m_applyButton->setText(
            tr("回退到 v%1").arg(version));
        m_statusLabel->setText(
            tr("将回退到 v%1。程序文件和受管插件会切换；用户文档、设置和扩展不会删除。较新版本写入的设置字段可能不被旧版本识别。")
                .arg(version));
    } else {
        m_applyButton->setText(
            tr("重新安装 v%1").arg(version));
        m_statusLabel->setText(
            tr("将以当前版本发布包重新覆盖受管程序文件。"));
    }
    m_applyButton->setEnabled(true);
}

void VersionManagerDialog::applySelectedVersion()
{
    QListWidgetItem* item =
        m_versionList->currentItem();
    if (!item || !m_service) {
        return;
    }
    const QString version =
        item->data(Qt::UserRole).toString();
    const int comparison =
        UpdateService::compareVersions(
            version, m_service->currentVersion());

    QString error;
    if (!m_service->installDirectoryWritable(&error)) {
        QMessageBox::warning(
            this, tr("无法切换版本"), error);
        return;
    }

    QString prompt;
    QString title;
    if (comparison < 0) {
        title = tr("确认回退版本");
        prompt = tr("即将从 v%1 回退到 v%2。\n\n"
                    "建议先备份重要笔记。更新器会保留用户文件和自定义 app.qss，"
                    "并在替换失败时自动回滚。\n\n"
                    "是否继续下载回退包？下载完成后将自动保存文档并重启回退。")
                     .arg(m_service->currentVersion(), version);
    } else if (comparison > 0) {
        title = tr("确认升级版本");
        prompt = tr("即将从 v%1 升级到 v%2。\n\n"
                    "是否继续下载更新包？下载完成后将自动保存文档、"
                    "关闭程序并安装新版本。")
                     .arg(m_service->currentVersion(), version);
    } else {
        title = tr("确认重新安装");
        prompt = tr("即将重新下载并安装 v%1。\n\n"
                    "是否继续？下载完成后将自动保存文档并重启重新安装。")
                     .arg(version);
    }
    if (QMessageBox::question(
            this, title, prompt,
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No) != QMessageBox::Yes) {
        return;
    }

    if (!m_service->selectRelease(version, true)) {
        QMessageBox::warning(
            this, tr("无法选择版本"),
            tr("未找到 v%1 的可用安装包。").arg(version));
        return;
    }
    accept();
    QTimer::singleShot(0, m_service, [service = m_service] {
        service->downloadUpdate(true);
    });
}
