#include "DocumentTabsController.h"
#include "DocumentTypes.h"

#include "../ai/ConversationController.h"
#include "../ui/ClosableListWidget.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QSignalBlocker>
#include <QTabBar>
#include <QToolButton>

namespace {
QIcon themedIcon(const QString& name, int size)
{
    return Nebula::Icons::icon(
        name, size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}
} // namespace

DocumentTabsController::DocumentTabsController(
    DocumentWorkspace* workspace,
    ConversationController* conversations,
    QMainWindow* window,
    QWidget* tabParent,
    QObject* parent)
    : QObject(parent)
    , m_workspace(workspace)
    , m_conversations(conversations)
    , m_window(window)
    , m_tabs(new QTabBar(tabParent))
    , m_dock(new QDockWidget(tr("打开的标签"), window))
    , m_list(new ClosableListWidget(m_dock))
{
    m_tabs->setObjectName(QStringLiteral("DocumentTabs"));
    m_tabs->setDrawBase(false);
    m_tabs->setDocumentMode(true);
    m_tabs->setExpanding(false);
    m_tabs->setMovable(true);
    m_tabs->setTabsClosable(false);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setIconSize(QSize(14, 14));
    m_tabs->setContextMenuPolicy(Qt::CustomContextMenu);

    m_dock->setObjectName(QStringLiteral("OpenDocumentsDock"));
    m_dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_dock->setFeatures(
        QDockWidget::DockWidgetClosable
        | QDockWidget::DockWidgetMovable
        | QDockWidget::DockWidgetFloatable);
    m_dock->setMinimumWidth(190);
    m_list->setObjectName(QStringLiteral("OpenDocumentsList"));
    m_list->setIconSize(QSize(14, 14));
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setUniformItemSizes(true);
    m_list->setSpacing(0);
    m_list->setCloseHandler([this](int row) {
        emit closeRequested(row);
    });
    m_list->setAlwaysShowClose(true);
    m_list->setContextMenuHandler(
        [this](int row, const QPoint& position) {
            showOpenDocumentsContextMenu(row, position);
        });
    m_dock->setWidget(m_list);
    window->addDockWidget(Qt::RightDockWidgetArea, m_dock);

    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (index >= 0) {
            emit activateRequested(index);
        }
    });
    connect(m_tabs, &QTabBar::tabMoved, this, [this](int from, int to) {
        m_workspace->move(from, to);
        m_workspace->setCurrentIndex(m_tabs->currentIndex());
        refreshOpenDocuments();
        emit reordered();
    });
    connect(m_tabs, &QTabBar::customContextMenuRequested,
            this, &DocumentTabsController::showTabContextMenu);
    connect(m_list, &QListWidget::currentRowChanged,
            this, [this](int row) {
                if (!m_refreshing && row >= 0
                    && row < m_tabs->count()) {
                    selectTab(row);
                }
            });
    connect(m_dock, &QDockWidget::visibilityChanged,
            this, &DocumentTabsController::visibilityChanged);
    refreshIcons();
}

QTabBar* DocumentTabsController::tabBar() const
{
    return m_tabs;
}

QDockWidget* DocumentTabsController::openDocumentsDock() const
{
    return m_dock;
}

void DocumentTabsController::addTab(int index)
{
    DocumentWorkspace::Tab* tab = m_workspace->at(index);
    if (!tab) {
        return;
    }
    m_tabs->addTab(tab->title);
    auto* closeButton = new QToolButton(m_tabs);
    closeButton->setObjectName(QStringLiteral("TabCloseButton"));
    closeButton->setAutoRaise(true);
    closeButton->setIconSize(QSize(12, 12));
    closeButton->setToolTip(tr("关闭标签页"));
    closeButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12));
    m_tabs->setTabButton(index, QTabBar::RightSide, closeButton);
    tab->closeButton = closeButton;
    connect(closeButton, &QToolButton::clicked, this, [this, tab] {
        const int currentIndex = m_workspace->indexOf(tab);
        if (currentIndex >= 0) {
            emit closeRequested(currentIndex);
        }
    });
    updateTab(index);
}

void DocumentTabsController::removeTab(int index)
{
    if (index < 0 || index >= m_tabs->count()) {
        return;
    }
    const QSignalBlocker blocker(m_tabs);
    m_tabs->removeTab(index);
}

void DocumentTabsController::updateTab(int index)
{
    const DocumentWorkspace::Tab* tab = m_workspace->at(index);
    if (!tab || index < 0 || index >= m_tabs->count()) {
        return;
    }
    const QString title = tab->title.isEmpty()
        ? tr("未命名.md") : tab->title;
    m_tabs->setTabText(
        index, tab->dirty ? title + QStringLiteral(" *") : title);
    m_tabs->setTabToolTip(index, tabToolTip(*tab));
    refreshOpenDocuments();
}

void DocumentTabsController::refreshIcons()
{
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_20_regular"), 14);
    const QIcon imageIcon = themedIcon(
        QStringLiteral("ic_fluent_image_20_regular"), 14);
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    const QIcon closeIcon = themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12);
    m_list->setCloseIcon(closeIcon);
    for (int index = 0; index < m_workspace->count(); ++index) {
        DocumentWorkspace::Tab* tab = m_workspace->at(index);
        m_tabs->setTabIcon(
            index,
            tab->type == DocumentWorkspace::Type::AiConversation
                ? aiIcon
                : (tab->type == DocumentWorkspace::Type::Settings
                       ? settingsIcon
                       : (tab->type
                                  == DocumentWorkspace::Type::Markdown
                              ? markdownIcon
                              : (tab->type
                                         == DocumentWorkspace::Type::Image
                                     ? imageIcon : documentIcon))));
        if (tab->closeButton) {
            tab->closeButton->setIcon(closeIcon);
        }
    }
    updateTab(m_workspace->currentIndex());
}

void DocumentTabsController::refreshOpenDocuments()
{
    if (m_refreshing) {
        return;
    }
    m_refreshing = true;
    const QSignalBlocker blocker(m_list);
    m_list->clear();
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_20_regular"), 14);
    const QIcon imageIcon = themedIcon(
        QStringLiteral("ic_fluent_image_20_regular"), 14);
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    for (int index = 0; index < m_workspace->count(); ++index) {
        const DocumentWorkspace::Tab* tab =
            m_workspace->at(index);
        const bool ai = tab->type
            == DocumentWorkspace::Type::AiConversation;
        const bool settings = tab->type
            == DocumentWorkspace::Type::Settings;
        auto* item = new QListWidgetItem(
            settings ? settingsIcon
                     : (ai ? aiIcon
                           : (tab->type
                                      == DocumentWorkspace::Type::Markdown
                                  ? markdownIcon
                                  : (tab->type
                                             == DocumentWorkspace::Type::Image
                                         ? imageIcon : documentIcon))),
            tab->dirty
                ? tab->title + QStringLiteral(" *")
                : tab->title,
            m_list);
        item->setToolTip(tabToolTip(*tab));
    }
    m_list->setCurrentRow(m_workspace->currentIndex());
    m_refreshing = false;
}

void DocumentTabsController::selectTab(int index, bool notify)
{
    if (index < 0 || index >= m_tabs->count()) {
        return;
    }
    if (notify) {
        m_tabs->setCurrentIndex(index);
        return;
    }
    const QSignalBlocker blocker(m_tabs);
    m_tabs->setCurrentIndex(index);
}

void DocumentTabsController::setOpenDocumentsVisible(bool visible)
{
    m_dock->setVisible(visible);
}

QString DocumentTabsController::tabToolTip(
    const DocumentWorkspace::Tab& tab) const
{
    const QString title = tab.title.isEmpty()
        ? tr("未命名.md") : tab.title;
    if (tab.type == DocumentWorkspace::Type::AiConversation) {
        const Conversation* conversation =
            m_conversations->findById(tab.conversationId);
        return conversation && !conversation->title.isEmpty()
            ? tr("NEBULA AI 对话\n%1").arg(conversation->title)
            : tr("NEBULA AI 对话");
    }
    if (tab.type == DocumentWorkspace::Type::Settings) {
        return tr("程序设置");
    }
    if (DocumentTypes::isEditable(tab.type)) {
        return (tab.filePath.isEmpty()
                    ? tr("%1\n%2\n尚未保存")
                          .arg(title, DocumentTypes::label(tab.type))
                    : tr("%1\n%2")
                          .arg(QDir::toNativeSeparators(tab.filePath),
                               DocumentTypes::label(tab.type)));
    }
    if (DocumentTypes::isReadOnlyFile(tab.type)) {
        return tab.filePath.isEmpty()
            ? tr("%1\n%2\n尚未打开").arg(
                  title, DocumentTypes::label(tab.type))
            : tr("%1\n%2").arg(
                  QDir::toNativeSeparators(tab.filePath),
                  DocumentTypes::label(tab.type));
    }
    return tab.filePath.isEmpty()
        ? tr("%1\n尚未保存").arg(title)
        : QDir::toNativeSeparators(tab.filePath);
}

void DocumentTabsController::showTabContextMenu(
    const QPoint& position)
{
    const int index = targetTabAt(position);
    if (index < 0) {
        return;
    }
    selectTab(index);
    const DocumentWorkspace::Tab* tab = m_workspace->at(index);
    const QString path =
        tab && (DocumentTypes::isEditable(tab->type)
                || DocumentTypes::isReadOnlyFile(tab->type))
        ? tab->filePath : QString();
    QMenu menu(m_tabs);
    QAction* close = menu.addAction(tr("关闭标签页"));
    QAction* closeAll = menu.addAction(tr("关闭所有标签页"));
    QAction* closeOthers = menu.addAction(tr("关闭其他标签页"));
    QAction* closeLeft = menu.addAction(tr("关闭左侧标签页"));
    QAction* closeRight = menu.addAction(tr("关闭右侧标签页"));
    closeLeft->setEnabled(index > 0);
    closeRight->setEnabled(index + 1 < m_tabs->count());
    closeOthers->setEnabled(m_tabs->count() > 1);
    menu.addSeparator();
    QAction* copyPath = menu.addAction(tr("复制路径"));
    QAction* openPath = menu.addAction(tr("打开所在路径"));
    copyPath->setEnabled(!path.isEmpty());
    openPath->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    connect(close, &QAction::triggered, this,
            [this, index] { emit closeRequested(index); });
    connect(closeAll, &QAction::triggered,
            this, &DocumentTabsController::closeAllRequested);
    connect(closeOthers, &QAction::triggered, this,
            [this, index] { emit closeOthersRequested(index); });
    connect(closeLeft, &QAction::triggered, this,
            [this, index] { emit closeLeftRequested(index); });
    connect(closeRight, &QAction::triggered, this,
            [this, index] { emit closeRightRequested(index); });
    connect(copyPath, &QAction::triggered, this,
            [path] {
                QApplication::clipboard()->setText(
                    QDir::toNativeSeparators(path));
            });
    connect(openPath, &QAction::triggered, this,
            [this, path] { emit openPathRequested(path); });
    menu.exec(m_tabs->mapToGlobal(position));
}

void DocumentTabsController::showOpenDocumentsContextMenu(
    int row, const QPoint& position)
{
    if (row < 0 || row >= m_workspace->count()) {
        return;
    }
    selectTab(row);
    const DocumentWorkspace::Tab* tab = m_workspace->at(row);
    const QString path =
        tab && (DocumentTypes::isEditable(tab->type)
                || DocumentTypes::isReadOnlyFile(tab->type))
        ? tab->filePath : QString();
    QMenu menu(m_list);
    QAction* close = menu.addAction(tr("关闭"));
    QAction* closeAll = menu.addAction(tr("关闭全部"));
    QAction* closeOthers = menu.addAction(tr("关闭其他"));
    QAction* closeAbove = menu.addAction(tr("关闭上方"));
    QAction* closeBelow = menu.addAction(tr("关闭下方"));
    closeAbove->setEnabled(row > 0);
    closeBelow->setEnabled(row + 1 < m_workspace->count());
    closeOthers->setEnabled(m_workspace->count() > 1);
    menu.addSeparator();
    QAction* openPath = menu.addAction(tr("打开所在路径"));
    openPath->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    connect(close, &QAction::triggered, this,
            [this, row] { emit closeRequested(row); });
    connect(closeAll, &QAction::triggered,
            this, &DocumentTabsController::closeAllRequested);
    connect(closeOthers, &QAction::triggered, this,
            [this, row] { emit closeOthersRequested(row); });
    connect(closeAbove, &QAction::triggered, this,
            [this, row] { emit closeLeftRequested(row); });
    connect(closeBelow, &QAction::triggered, this,
            [this, row] { emit closeRightRequested(row); });
    connect(openPath, &QAction::triggered, this,
            [this, path] { emit openPathRequested(path); });
    menu.exec(m_list->viewport()->mapToGlobal(position));
}

int DocumentTabsController::targetTabAt(
    const QPoint& position) const
{
    if (m_workspace->isEmpty()) {
        return -1;
    }
    int index = m_tabs->tabAt(position);
    if (index < 0 || index >= m_workspace->count()) {
        index = m_workspace->currentIndex();
    }
    return index >= 0 && index < m_workspace->count()
        ? index : -1;
}
