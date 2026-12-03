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
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QSignalBlocker>
#include <QTabBar>
#include <QToolButton>
#include <QWidgetAction>

namespace {
constexpr int kDefaultTabStripWidth = 640;
constexpr int kMinTabWidth = 100;
constexpr int kMaxTabWidth = 220;
constexpr int kTabChromeWidth = 84;
constexpr int kOverflowButtonWidth = 24;
constexpr int kOverflowButtonGap = 8;

QIcon themedIcon(const QString& name, int size)
{
    return Nebula::Icons::icon(
        name, size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}

QWidgetAction* addDangerAction(
    QMenu& menu, const QString& text,
    const QString& objectName, const QIcon& icon)
{
    auto* action = new QWidgetAction(&menu);
    action->setObjectName(objectName);
    action->setText(text);
    action->setIcon(icon);
    auto* button = new QToolButton(&menu);
    button->setObjectName(QStringLiteral("TabDangerMenuItem"));
    button->setAutoRaise(true);
    button->setText(text);
    button->setIcon(icon);
    button->setIconSize(QSize(16, 16));
    button->setToolButtonStyle(
        Qt::ToolButtonTextBesideIcon);
    button->setMinimumHeight(30);
    button->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Fixed);
    action->setDefaultWidget(button);
    menu.addAction(action);
    QObject::connect(
        button, &QToolButton::clicked,
        &menu, [&menu, action] {
            menu.close();
            action->trigger();
        });
    return action;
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
    , m_tabStrip(new QWidget(tabParent))
    , m_tabs(new QTabBar(m_tabStrip))
    , m_newTabButton(new QToolButton(m_tabStrip))
    , m_overflowButton(new QToolButton(m_tabStrip))
    , m_overflowMenu(new QMenu(m_overflowButton))
    , m_dock(new QDockWidget(tr("打开的标签"), window))
    , m_list(new ClosableListWidget(m_dock))
{
    setObjectName(QStringLiteral("DocumentTabsController"));
    m_tabStrip->setObjectName(
        QStringLiteral("DocumentTabStrip"));
    m_tabStrip->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Preferred);
    auto* tabStripLayout = new QHBoxLayout(m_tabStrip);
    tabStripLayout->setContentsMargins(0, 0, 0, 0);
    tabStripLayout->setSpacing(8);
    tabStripLayout->addWidget(m_tabs);
    tabStripLayout->addWidget(m_overflowButton);

    m_tabs->setObjectName(QStringLiteral("DocumentTabs"));
    m_tabs->setDrawBase(false);
    m_tabs->setDocumentMode(true);
    m_tabs->setExpanding(false);
    m_tabs->setMovable(true);
    m_tabs->setTabsClosable(false);
    m_tabs->setUsesScrollButtons(false);
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setIconSize(QSize(14, 14));
    m_tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tabs->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Preferred);

    m_newTabButton->setObjectName(
        QStringLiteral("DocumentTabsNewButton"));
    m_newTabButton->setAutoRaise(true);
    m_newTabButton->setFixedSize(34, 34);
    m_newTabButton->setIconSize(QSize(16, 16));
    m_newTabButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_newTabButton->setToolTip(tr("新建标签页"));
    m_newTabButton->setAccessibleName(tr("新建标签页"));
    connect(
        m_newTabButton, &QToolButton::clicked,
        this, &DocumentTabsController::newTabRequested);

    m_overflowButton->setObjectName(
        QStringLiteral("DocumentTabsOverflowButton"));
    m_overflowButton->setAutoRaise(true);
    m_overflowButton->setFixedSize(24, 30);
    m_overflowButton->setIconSize(QSize(14, 14));
    m_overflowButton->setToolButtonStyle(
        Qt::ToolButtonIconOnly);
    m_overflowButton->setPopupMode(
        QToolButton::InstantPopup);
    m_overflowButton->setToolTip(tr("显示全部标签页"));
    m_overflowButton->setAccessibleName(tr("显示全部标签页"));
    m_overflowButton->setMenu(m_overflowMenu);
    m_overflowButton->hide();

    m_overflowMenu->setObjectName(
        QStringLiteral("DocumentTabsOverflowMenu"));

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
        if (!m_rebuildingTabs && index >= 0) {
            const int workspaceIndex =
                workspaceIndexForVisible(index);
            if (workspaceIndex >= 0) {
                emit activateRequested(workspaceIndex);
            }
        }
    });
    connect(m_tabs, &QTabBar::tabMoved, this, [this](int from, int to) {
        const int workspaceFrom =
            workspaceIndexForVisible(from);
        const int workspaceTo =
            workspaceIndexForVisible(to);
        if (workspaceFrom < 0 || workspaceTo < 0) {
            return;
        }
        m_workspace->move(workspaceFrom, workspaceTo);
        rebuildVisibleTabs(m_workspace->currentIndex());
        refreshOpenDocuments();
        emit reordered();
    });
    connect(m_tabs, &QTabBar::customContextMenuRequested,
            this, &DocumentTabsController::showTabContextMenu);
    connect(m_list, &QListWidget::currentRowChanged,
            this, [this](int row) {
                if (!m_refreshing && row >= 0
                    && row < m_workspace->count()) {
                    selectTab(row);
                }
            });
    connect(m_dock, &QDockWidget::visibilityChanged,
            this, &DocumentTabsController::visibilityChanged);
    connect(m_overflowMenu, &QMenu::aboutToShow,
            this, &DocumentTabsController::rebuildOverflowMenu);
    refreshIcons();
}

QTabBar* DocumentTabsController::tabBar() const
{
    return m_tabs;
}

QWidget* DocumentTabsController::tabStrip() const
{
    return m_tabStrip;
}

QToolButton* DocumentTabsController::newTabButton() const
{
    return m_newTabButton;
}

QToolButton* DocumentTabsController::overflowButton() const
{
    return m_overflowButton;
}

void DocumentTabsController::setAvailableWidth(int width)
{
    width = qMax(0, width);
    if (m_availableWidth == width) {
        return;
    }
    m_availableWidth = width;
    rebuildVisibleTabs();
}

QDockWidget* DocumentTabsController::openDocumentsDock() const
{
    return m_dock;
}

void DocumentTabsController::addTab(int index)
{
    Q_UNUSED(index)
    rebuildVisibleTabs();
}

void DocumentTabsController::removeTab(int index)
{
    Q_UNUSED(index)
    rebuildVisibleTabs();
}

void DocumentTabsController::updateTab(int index)
{
    const DocumentWorkspace::Tab* tab = m_workspace->at(index);
    if (!tab || index < 0 || index >= m_workspace->count()) {
        return;
    }
    const int visibleIndex =
        visibleIndexForWorkspace(index);
    if (visibleIndex < 0
        && index == m_workspace->currentIndex()) {
        rebuildVisibleTabs(index);
        return;
    }
    if (visibleIndex < 0) {
        refreshOpenDocuments();
        return;
    }
    const QString title = tab->title.isEmpty()
        ? tr("未命名.md") : tab->title;
    m_tabs->setTabText(
        visibleIndex,
        tab->dirty ? title + QStringLiteral(" *") : title);
    m_tabs->setTabToolTip(
        visibleIndex, tabToolTip(*tab));
    refreshOpenDocuments();
}

void DocumentTabsController::refreshTabs()
{
    rebuildVisibleTabs();
}

int DocumentTabsController::visibleIndexForWorkspace(
    int index) const
{
    return m_visibleWorkspaceIndices.indexOf(index);
}

int DocumentTabsController::workspaceIndexForVisible(
    int index) const
{
    return index >= 0 && index < m_visibleWorkspaceIndices.size()
        ? m_visibleWorkspaceIndices.at(index) : -1;
}

void DocumentTabsController::rebuildVisibleTabs(int preferredIndex)
{
    if (m_rebuildingTabs) {
        return;
    }
    m_rebuildingTabs = true;

    const int workspaceCount = m_workspace->count();
    int activeIndex = preferredIndex >= 0
        ? preferredIndex : m_workspace->currentIndex();
    if (workspaceCount > 0) {
        activeIndex = qBound(0, activeIndex, workspaceCount - 1);
    } else {
        activeIndex = -1;
    }

    QVector<int> tabWidths;
    tabWidths.reserve(workspaceCount);
    int totalTabWidth = 0;
    const QFontMetrics metrics(m_tabs->font());
    for (int index = 0; index < workspaceCount; ++index) {
        const DocumentWorkspace::Tab* tab = m_workspace->at(index);
        const QString title = tab && !tab->title.isEmpty()
            ? tab->title : tr("未命名.md");
        const int width = qBound(
            kMinTabWidth,
            metrics.horizontalAdvance(title + QStringLiteral(" *"))
                + kTabChromeWidth,
            kMaxTabWidth);
        tabWidths.append(width);
        totalTabWidth += width;
    }

    const int stripLimit =
        m_availableWidth > 0 ? m_availableWidth
                             : kDefaultTabStripWidth;
    const bool needsOverflow =
        workspaceCount > 1 && totalTabWidth > stripLimit;
    QVector<int> visibleIndices;
    if (!needsOverflow) {
        visibleIndices.reserve(workspaceCount);
        for (int index = 0; index < workspaceCount; ++index) {
            visibleIndices.append(index);
        }
    } else {
        const int tabBudget = qMax(
            0,
            stripLimit - kOverflowButtonGap
                - kOverflowButtonWidth);
        visibleIndices.append(activeIndex);
        int usedWidth = tabWidths.at(activeIndex);

        for (int index = activeIndex - 1; index >= 0; --index) {
            if (usedWidth + tabWidths.at(index) > tabBudget) {
                break;
            }
            usedWidth += tabWidths.at(index);
            visibleIndices.prepend(index);
        }
        for (int index = activeIndex + 1;
             index < workspaceCount; ++index) {
            if (usedWidth + tabWidths.at(index) > tabBudget) {
                break;
            }
            usedWidth += tabWidths.at(index);
            visibleIndices.append(index);
        }
    }

    for (int index = 0; index < workspaceCount; ++index) {
        if (DocumentWorkspace::Tab* tab = m_workspace->at(index)) {
            tab->closeButton = nullptr;
        }
    }

    {
        const QSignalBlocker blocker(m_tabs);
        while (m_tabs->count() > 0) {
            m_tabs->removeTab(m_tabs->count() - 1);
        }
        m_visibleWorkspaceIndices = visibleIndices;
        for (int workspaceIndex : visibleIndices) {
            DocumentWorkspace::Tab* tab =
                m_workspace->at(workspaceIndex);
            if (!tab) {
                continue;
            }
            const int visibleIndex = m_tabs->addTab(tab->title);
            auto* closeButton = new QToolButton(m_tabs);
            closeButton->setObjectName(
                QStringLiteral("TabCloseButton"));
            closeButton->setAutoRaise(true);
            closeButton->setIconSize(QSize(12, 12));
            closeButton->setToolTip(tr("关闭标签页"));
            m_tabs->setTabButton(
                visibleIndex, QTabBar::RightSide,
                closeButton);
            tab->closeButton = closeButton;
            connect(closeButton, &QToolButton::clicked,
                    this, [this, tab] {
                const int currentIndex =
                    m_workspace->indexOf(tab);
                if (currentIndex >= 0) {
                    emit closeRequested(currentIndex);
                }
            });
        }
        m_tabs->setCurrentIndex(
            visibleIndexForWorkspace(activeIndex));
    }

    const bool hasOverflow =
        visibleIndices.size() < workspaceCount;
    m_overflowButton->setVisible(hasOverflow);
    const int overflowCost = hasOverflow
        ? kOverflowButtonGap + kOverflowButtonWidth
        : 0;
    int tabWidth = qMax(0, m_tabs->sizeHint().width());
    for (int index = 0; index < m_tabs->count(); ++index) {
        tabWidth = qMax(
            tabWidth,
            m_tabs->tabRect(index).right() + 9);
    }
    if (m_availableWidth > 0) {
        tabWidth = qMin(
            tabWidth,
            qMax(0, m_availableWidth - overflowCost));
    }
    m_tabs->setFixedWidth(tabWidth);
    m_tabStrip->setFixedWidth(
        m_availableWidth > 0
            ? qMin(
                  tabWidth + overflowCost,
                  m_availableWidth)
            : tabWidth + overflowCost);

    m_rebuildingTabs = false;
    refreshIcons();
}

void DocumentTabsController::refreshIcons()
{
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_20_regular"), 14);
    const QIcon imageIcon = themedIcon(
        QStringLiteral("ic_fluent_image_20_regular"), 14);
    m_newTabButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_add_20_regular"), 16));
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon graphIcon = themedIcon(
        QStringLiteral("ic_fluent_flowchart_20_regular"), 14);
    const QIcon extensionsIcon = themedIcon(
        QStringLiteral("ic_fluent_puzzle_piece_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    const QIcon closeIcon = themedIcon(
        QStringLiteral("ic_fluent_dismiss_12_regular"), 12);
    m_list->setCloseIcon(closeIcon);
    auto iconForTab = [&](const DocumentWorkspace::Tab& tab) {
        return
            tab.type == DocumentWorkspace::Type::AiConversation
                ? aiIcon
                : (tab.type == DocumentWorkspace::Type::Settings
                       ? settingsIcon
                       : (tab.type
                                  == DocumentWorkspace::Type::AiExtensions
                              ? extensionsIcon
                       : (tab.type
                                  == DocumentWorkspace::Type::RelationshipGraph
                              ? graphIcon
                       : (tab.type
                                  == DocumentWorkspace::Type::Markdown
                              ? markdownIcon
                              : (tab.type
                                         == DocumentWorkspace::Type::Image
                                     ? imageIcon : documentIcon)))));
    };
    for (int visibleIndex = 0;
         visibleIndex < m_visibleWorkspaceIndices.size();
         ++visibleIndex) {
        const int workspaceIndex =
            m_visibleWorkspaceIndices.at(visibleIndex);
        DocumentWorkspace::Tab* tab =
            m_workspace->at(workspaceIndex);
        if (!tab) {
            continue;
        }
        m_tabs->setTabIcon(
            visibleIndex, iconForTab(*tab));
        const QString title = tab->title.isEmpty()
            ? tr("未命名.md") : tab->title;
        m_tabs->setTabText(
            visibleIndex,
            tab->dirty ? title + QStringLiteral(" *") : title);
        m_tabs->setTabToolTip(
            visibleIndex, tabToolTip(*tab));
        if (tab->closeButton) {
            tab->closeButton->setIcon(closeIcon);
        }
    }
    m_overflowButton->setIcon(themedIcon(
        QStringLiteral("ic_fluent_chevron_down_20_regular"), 14));
    int tabWidth = qMax(0, m_tabs->sizeHint().width());
    for (int index = 0; index < m_tabs->count(); ++index) {
        tabWidth = qMax(
            tabWidth,
            m_tabs->tabRect(index).right() + 9);
    }
    m_tabs->setFixedWidth(tabWidth);
    const bool hasOverflow =
        m_visibleWorkspaceIndices.size()
        < m_workspace->count();
    const int overflowCost = hasOverflow
        ? kOverflowButtonGap + kOverflowButtonWidth
        : 0;
    if (m_availableWidth > 0) {
        tabWidth = qMin(
            tabWidth,
            qMax(0, m_availableWidth - overflowCost));
    }
    m_tabStrip->setFixedWidth(
        m_availableWidth > 0
            ? qMin(
                  tabWidth + overflowCost,
                  m_availableWidth)
            : tabWidth + overflowCost);
    refreshOpenDocuments();
}

void DocumentTabsController::rebuildOverflowMenu()
{
    m_overflowMenu->clear();
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_20_regular"), 14);
    const QIcon imageIcon = themedIcon(
        QStringLiteral("ic_fluent_image_20_regular"), 14);
    const QIcon aiIcon = themedIcon(
        QStringLiteral("ic_fluent_sparkle_20_regular"), 14);
    const QIcon graphIcon = themedIcon(
        QStringLiteral("ic_fluent_flowchart_20_regular"), 14);
    const QIcon extensionsIcon = themedIcon(
        QStringLiteral("ic_fluent_puzzle_piece_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    for (int index = 0; index < m_workspace->count(); ++index) {
        const DocumentWorkspace::Tab* tab =
            m_workspace->at(index);
        if (!tab) {
            continue;
        }
        const QIcon icon =
            tab->type == DocumentWorkspace::Type::AiConversation
            ? aiIcon
            : (tab->type == DocumentWorkspace::Type::Settings
                   ? settingsIcon
                   : (tab->type
                              == DocumentWorkspace::Type::AiExtensions
                          ? extensionsIcon
                   : (tab->type
                              == DocumentWorkspace::Type::RelationshipGraph
                          ? graphIcon
                   : (tab->type == DocumentWorkspace::Type::Markdown
                          ? markdownIcon
                          : (tab->type == DocumentWorkspace::Type::Image
                                 ? imageIcon : documentIcon)))));
        const QString title = tab->title.isEmpty()
            ? tr("未命名.md") : tab->title;
        QAction* action = m_overflowMenu->addAction(
            icon,
            tab->dirty
                ? title + QStringLiteral(" *") : title);
        action->setCheckable(true);
        action->setChecked(index == m_workspace->currentIndex());
        connect(action, &QAction::triggered, this,
                [this, index] { selectTab(index); });
    }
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
    const QIcon graphIcon = themedIcon(
        QStringLiteral("ic_fluent_flowchart_20_regular"), 14);
    const QIcon extensionsIcon = themedIcon(
        QStringLiteral("ic_fluent_puzzle_piece_20_regular"), 14);
    const QIcon settingsIcon = themedIcon(
        QStringLiteral("ic_fluent_settings_20_regular"), 14);
    for (int index = 0; index < m_workspace->count(); ++index) {
        const DocumentWorkspace::Tab* tab =
            m_workspace->at(index);
        const bool ai = tab->type
            == DocumentWorkspace::Type::AiConversation;
        const bool settings = tab->type
            == DocumentWorkspace::Type::Settings;
        const bool graph = tab->type
            == DocumentWorkspace::Type::RelationshipGraph;
        const bool extensions = tab->type
            == DocumentWorkspace::Type::AiExtensions;
        auto* item = new QListWidgetItem(
            settings ? settingsIcon
                     : (extensions ? extensionsIcon
                           : (graph ? graphIcon
                           : (ai ? aiIcon
                           : (tab->type
                                      == DocumentWorkspace::Type::Markdown
                                  ? markdownIcon
                                  : (tab->type
                                             == DocumentWorkspace::Type::Image
                                         ? imageIcon : documentIcon))))),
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
    if (index < 0 || index >= m_workspace->count()) {
        return;
    }
    int visibleIndex = visibleIndexForWorkspace(index);
    if (visibleIndex < 0) {
        rebuildVisibleTabs(index);
        visibleIndex = visibleIndexForWorkspace(index);
    }
    if (visibleIndex < 0) {
        return;
    }
    {
        const QSignalBlocker blocker(m_tabs);
        m_tabs->setCurrentIndex(visibleIndex);
    }
    if (notify) {
        emit activateRequested(index);
    }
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
    if (tab.type == DocumentWorkspace::Type::RelationshipGraph) {
        return tr("当前笔记两跳关系图谱");
    }
    if (tab.type == DocumentWorkspace::Type::AiExtensions) {
        return tr("管理 Skills 与 MCP 扩展");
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
    QMenu menu(m_tabs);
    populateTabContextMenu(menu, index);
    menu.exec(m_tabs->mapToGlobal(position));
}

void DocumentTabsController::populateTabContextMenu(
    QMenu& menu, int index)
{
    if (index < 0 || index >= m_workspace->count()) {
        return;
    }
    const DocumentWorkspace::Tab* tab = m_workspace->at(index);
    const QString path =
        tab && (DocumentTypes::isEditable(tab->type)
                || DocumentTypes::isReadOnlyFile(tab->type))
        ? tab->filePath : QString();
    QAction* close = menu.addAction(tr("关闭标签页"));
    QAction* closeAll = menu.addAction(tr("关闭所有标签页"));
    QAction* closeOthers = menu.addAction(tr("关闭其他标签页"));
    QAction* closeLeft = menu.addAction(tr("关闭左侧标签页"));
    QAction* closeRight = menu.addAction(tr("关闭右侧标签页"));
    closeLeft->setEnabled(index > 0);
    closeRight->setEnabled(index + 1 < m_workspace->count());
    closeOthers->setEnabled(m_workspace->count() > 1);
    menu.addSeparator();
    QAction* saveAs = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_save_edit_20_regular"), 16),
        tr("另存为..."));
    QAction* exportHtml = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_document_20_regular"), 16),
        tr("导出 HTML..."));
    QAction* exportPdf = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_print_20_regular"), 16),
        tr("导出 PDF..."));
    saveAs->setObjectName(QStringLiteral("TabSaveAsAction"));
    exportHtml->setObjectName(
        QStringLiteral("TabExportHtmlAction"));
    exportPdf->setObjectName(
        QStringLiteral("TabExportPdfAction"));
    const bool editable =
        tab && DocumentTypes::isEditable(tab->type);
    saveAs->setEnabled(editable);
    exportHtml->setEnabled(editable);
    exportPdf->setEnabled(editable);
    menu.addSeparator();
    QAction* copyPath = menu.addAction(tr("复制路径"));
    QAction* openPath = menu.addAction(tr("打开所在路径"));
    copyPath->setEnabled(!path.isEmpty());
    openPath->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    menu.addSeparator();
    QAction* rename = menu.addAction(
        themedIcon(
            QStringLiteral("ic_fluent_rename_20_regular"), 16),
        tr("重命名"));
    rename->setObjectName(QStringLiteral("TabRenameFileAction"));
    rename->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    menu.addSeparator();
    QWidgetAction* deleteFile = addDangerAction(
        menu, tr("删除文件"),
        QStringLiteral("TabDeleteFileAction"),
        Nebula::Icons::icon(
            QStringLiteral("ic_fluent_delete_20_regular"),
            16, QColor(QStringLiteral("#F05B62"))));
    deleteFile->setEnabled(
        !path.isEmpty() && QFileInfo::exists(path));
    deleteFile->defaultWidget()->setEnabled(
        deleteFile->isEnabled());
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
    connect(saveAs, &QAction::triggered, this,
            [this, index] { emit saveAsRequested(index); });
    connect(exportHtml, &QAction::triggered, this,
            [this, index] { emit exportHtmlRequested(index); });
    connect(exportPdf, &QAction::triggered, this,
            [this, index] { emit exportPdfRequested(index); });
    connect(copyPath, &QAction::triggered, this,
            [path] {
                QApplication::clipboard()->setText(
                    QDir::toNativeSeparators(path));
            });
    connect(openPath, &QAction::triggered, this,
            [this, path] { emit openPathRequested(path); });
    connect(rename, &QAction::triggered, this,
            [this, index] { emit renameFileRequested(index); });
    connect(deleteFile, &QAction::triggered, this,
            [this, index] { emit deleteFileRequested(index); });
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
    const int visibleIndex = m_tabs->tabAt(position);
    int index = workspaceIndexForVisible(visibleIndex);
    if (index < 0) {
        index = m_workspace->currentIndex();
    }
    return index >= 0 && index < m_workspace->count()
        ? index : -1;
}
