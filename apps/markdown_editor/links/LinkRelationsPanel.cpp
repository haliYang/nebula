#include "LinkRelationsPanel.h"

#include "RelationGraphWidget.h"

#include <nebula/icons/IconCatalog.h>

#include <QApplication>
#include <QEvent>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QStackedWidget>
#include <QToolButton>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>

namespace {
constexpr int kOccurrencePathRole = Qt::UserRole;
constexpr int kOccurrenceFragmentRole = Qt::UserRole + 1;
constexpr int kOccurrenceLineRole = Qt::UserRole + 2;
constexpr int kOccurrenceBacklinkRole = Qt::UserRole + 3;
constexpr int kOccurrenceResolvedRole = Qt::UserRole + 4;

QString normalizedContextPath(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    const QString normalized = QDir::cleanPath(
        QDir::fromNativeSeparators(
            canonical.isEmpty()
                ? info.absoluteFilePath() : canonical));
#ifdef Q_OS_WIN
    return normalized.toLower();
#else
    return normalized;
#endif
}

QToolButton* createToolButton(
    const QString& objectName,
    const QString& toolTip,
    QWidget* parent)
{
    auto* button = new QToolButton(parent);
    button->setObjectName(objectName);
    button->setAutoRaise(true);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIconSize(QSize(17, 17));
    button->setFixedSize(26, 26);
    button->setToolTip(toolTip);
    button->setAccessibleName(toolTip);
    return button;
}

class RelationTreeWidget final : public QTreeWidget
{
public:
    explicit RelationTreeWidget(QWidget* parent = nullptr)
        : QTreeWidget(parent)
    {
    }

    std::function<void(QTreeWidgetItem*)> occurrenceDoubleClicked;

protected:
    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        QTreeWidgetItem* item = itemAt(event->pos());
        if (item && item->parent()
            && occurrenceDoubleClicked) {
            occurrenceDoubleClicked(item);
            event->accept();
            return;
        }
        QTreeWidget::mouseDoubleClickEvent(event);
    }
};
}

LinkRelationsPanel::LinkRelationsPanel(
    Direction direction, QWidget* parent)
    : QWidget(parent)
    , m_direction(direction)
{
    setObjectName(
        direction == Direction::Backlinks
            ? QStringLiteral("BacklinksPanel")
            : QStringLiteral("OutlinksPanel"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* toolbar = new QWidget(this);
    toolbar->setObjectName(
        QStringLiteral("RelationPanelToolbar"));
    auto* toolbarLayout = new QHBoxLayout(toolbar);
    toolbarLayout->setContentsMargins(8, 5, 8, 5);
    toolbarLayout->setSpacing(4);

    m_listButton = createToolButton(
        QStringLiteral("RelationListModeButton"),
        tr("以抽屉列表显示关系"),
        toolbar);
    m_graphButton = createToolButton(
        QStringLiteral("RelationGraphModeButton"),
        tr("以动画拓扑图显示关系"),
        toolbar);
    m_listButton->setCheckable(true);
    m_graphButton->setCheckable(true);
    m_listButton->setChecked(true);

    m_summaryLabel = new QLabel(toolbar);
    m_summaryLabel->setObjectName(
        QStringLiteral("RelationSummary"));
    m_summaryLabel->setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_summaryLabel->setAlignment(
        Qt::AlignRight | Qt::AlignVCenter);

    toolbarLayout->addWidget(m_listButton);
    toolbarLayout->addWidget(m_graphButton);
    toolbarLayout->addWidget(m_summaryLabel, 1);
    layout->addWidget(toolbar);

    m_stack = new QStackedWidget(this);
    auto* relationTree = new RelationTreeWidget(m_stack);
    m_tree = relationTree;
    m_tree->setObjectName(
        QStringLiteral("RelationDrawerTree"));
    m_tree->setHeaderHidden(true);
    m_tree->setAlternatingRowColors(false);
    m_tree->setWordWrap(true);
    m_tree->setRootIsDecorated(true);
    m_tree->setItemsExpandable(true);
    m_tree->setIndentation(18);
    m_tree->setSelectionMode(
        QAbstractItemView::SingleSelection);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_stack->addWidget(m_tree);
    m_clickTimer = new QTimer(this);
    m_clickTimer->setSingleShot(true);
    connect(m_clickTimer, &QTimer::timeout, this, [this] {
        if (!m_pendingClickPath.isEmpty()
            || (!m_pendingClickBacklink
                && m_pendingClickLine > 0)) {
            emit referenceActivated(
                m_pendingClickPath,
                m_pendingClickFragment,
                m_pendingClickLine,
                m_pendingClickBacklink);
        }
    });

    m_graph = new RelationGraphWidget(m_stack);
    m_graph->setDirection(
        direction == Direction::Backlinks
            ? RelationGraphWidget::Direction::Backlinks
            : RelationGraphWidget::Direction::Outlinks);
    m_stack->addWidget(m_graph);

    m_emptyLabel = new QLabel(m_stack);
    m_emptyLabel->setObjectName(
        QStringLiteral("RelationEmpty"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    m_stack->addWidget(m_emptyLabel);
    layout->addWidget(m_stack, 1);

    connect(m_listButton, &QToolButton::clicked,
            this, [this] { setViewMode(ViewMode::List); });
    connect(m_graphButton, &QToolButton::clicked,
            this, [this] { setViewMode(ViewMode::Graph); });
    connect(
        m_tree, &QTreeWidget::itemClicked,
        this,
        [this](QTreeWidgetItem* item, int) {
            if (!item || !item->parent()) {
                return;
            }
            if (m_direction == Direction::Backlinks) {
                return;
            }
            const QString path =
                item->data(0, kOccurrencePathRole).toString();
            m_pendingClickPath = path;
            m_pendingClickFragment =
                item->data(
                    0, kOccurrenceFragmentRole).toString();
            m_pendingClickLine =
                item->data(
                    0, kOccurrenceLineRole).toInt();
            m_pendingClickBacklink =
                item->data(
                    0, kOccurrenceBacklinkRole).toBool();
            m_clickTimer->start(
                QApplication::doubleClickInterval());
        });
    relationTree->occurrenceDoubleClicked =
        [this](QTreeWidgetItem* item) {
            if (!item) {
                return;
            }
            const QString path =
                item->data(0, kOccurrencePathRole).toString();
            if (!path.isEmpty()) {
                m_clickTimer->stop();
                emit fileOpenRequested(path);
            }
        };
    connect(
        m_tree, &QTreeWidget::customContextMenuRequested,
        this,
        [this](const QPoint& position) {
            QTreeWidgetItem* item =
                m_tree->itemAt(position);
            if (!item || !item->parent()) {
                return;
            }
            const QString path =
                item->data(0, kOccurrencePathRole).toString();
            const bool resolved =
                item->data(
                    0, kOccurrenceResolvedRole).toBool()
                && !path.isEmpty();
            const bool backlink =
                item->data(
                    0, kOccurrenceBacklinkRole).toBool();
            const int line =
                item->data(
                    0, kOccurrenceLineRole).toInt();
            QMenu menu(this);
            QAction* locateAction =
                menu.addAction(tr("定位到链接位置"));
            QAction* openAction =
                menu.addAction(tr("打开文件"));
            QAction* revealAction =
                menu.addAction(tr("在资源管理器中显示"));
            locateAction->setEnabled(
                backlink ? resolved : line > 0);
            openAction->setEnabled(resolved);
            revealAction->setEnabled(resolved);
            QAction* selected = menu.exec(
                m_tree->viewport()->mapToGlobal(position));
            if (selected == locateAction && resolved) {
                emit referenceActivated(
                    path,
                    item->data(
                        0, kOccurrenceFragmentRole).toString(),
                    line, backlink);
            } else if (selected == openAction && resolved) {
                emit fileOpenRequested(path);
            } else if (selected == revealAction && resolved) {
                emit revealPathRequested(path);
            }
        });
    connect(m_graph, &RelationGraphWidget::noteActivated,
            this, &LinkRelationsPanel::fileOpenRequested);
    connect(
        m_graph, &RelationGraphWidget::noteContextRequested,
        this,
        [this](const QString& path,
               const QPoint& globalPosition) {
            QMenu menu(this);
            QAction* openAction =
                menu.addAction(tr("打开文件"));
            QAction* revealAction =
                menu.addAction(tr("在资源管理器中显示"));
            QAction* selected =
                menu.exec(globalPosition);
            if (selected == openAction) {
                emit fileOpenRequested(path);
            } else if (selected == revealAction) {
                emit revealPathRequested(path);
            }
        });
    connect(
        m_graph, &RelationGraphWidget::backgroundContextRequested,
        this,
        [this](const QPoint& globalPosition) {
            QMenu menu(this);
            QAction* expandAction =
                menu.addAction(tr("展开全部"));
            QAction* collapseAction =
                menu.addAction(tr("收起全部"));
            QAction* selected = menu.exec(globalPosition);
            if (selected == expandAction) {
                m_graph->setAllGroupsExpanded(true);
            } else if (selected == collapseAction) {
                m_graph->setAllGroupsExpanded(false);
            }
        });

    m_emptyLabel->setText(
        direction == Direction::Backlinks
            ? tr("正在查找引用当前文档的笔记...")
            : tr("正在查找当前文档的出链..."));
    m_stack->setCurrentWidget(m_emptyLabel);
    refreshIcons();
}

LinkRelationsPanel::Direction
LinkRelationsPanel::direction() const
{
    return m_direction;
}

void LinkRelationsPanel::setLoading(
    const QString& path, const QString& title)
{
    m_clickTimer->stop();
    m_pendingClickPath.clear();
    const QString normalizedPath =
        normalizedContextPath(path);
    const QString previousPath =
        normalizedContextPath(m_result.currentPath);
    const bool contextChanged =
        (!path.isEmpty() && previousPath != normalizedPath)
        || (path.isEmpty()
            && m_result.currentTitle != title);
    if (contextChanged) {
        m_result = {};
        m_result.currentPath = path;
        m_result.currentTitle = title;
        m_graph->setData(title, {});
        m_tree->clear();
        m_treeNeedsRebuild = true;
    }
    m_summaryLabel->setText(tr("扫描中..."));
    if (!entries().isEmpty()) {
        return;
    }
    m_emptyLabel->setText(
        m_direction == Direction::Backlinks
            ? tr("正在查找引用当前文档的笔记...")
            : tr("正在查找当前文档的出链..."));
    m_stack->setCurrentWidget(m_emptyLabel);
}

void LinkRelationsPanel::setRelations(
    const MarkdownRelationsResult& result)
{
    m_result = result;
    m_graph->setData(result.currentTitle, entries());
    m_treeNeedsRebuild = true;
    if (m_viewMode == ViewMode::List) {
        rebuildTree();
    }
    updateEmptyState();
}

void LinkRelationsPanel::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange) {
        refreshIcons();
    }
}

const QVector<MarkdownRelationEntry>&
LinkRelationsPanel::entries() const
{
    return m_direction == Direction::Backlinks
        ? m_result.backlinks : m_result.outlinks;
}

void LinkRelationsPanel::setViewMode(ViewMode mode)
{
    m_viewMode = mode;
    m_listButton->setChecked(mode == ViewMode::List);
    m_graphButton->setChecked(mode == ViewMode::Graph);
    if (mode == ViewMode::List && m_treeNeedsRebuild) {
        rebuildTree();
    }
    updateEmptyState();
}

void LinkRelationsPanel::rebuildTree()
{
    m_treeNeedsRebuild = false;
    m_tree->clear();
    const QColor textColor =
        palette().color(QPalette::Text);
    const QColor mutedColor =
        palette().color(QPalette::Disabled, QPalette::Text);
    const QIcon linkIcon = Nebula::Icons::icon(
        QStringLiteral("ic_fluent_link_20_regular"),
        14, textColor);
    const QIcon unresolvedIcon = Nebula::Icons::icon(
        QStringLiteral("ic_fluent_warning_20_regular"),
        14, mutedColor);

    for (const MarkdownRelationEntry& entry : entries()) {
        auto* drawer = new QTreeWidgetItem(m_tree);
        const QString title =
            tr("%1  ×%2")
                .arg(entry.title)
                .arg(qMax(1, entry.references.size()));
        drawer->setText(0, title);
        drawer->setIcon(
            0,
            entry.resolved ? linkIcon : unresolvedIcon);
        drawer->setToolTip(
            0,
            entry.resolved
                ? entry.notePath
                : tr("此链接在当前知识库中无法解析：%1")
                      .arg(entry.label));
        drawer->setExpanded(false);
        if (!entry.resolved) {
            drawer->setForeground(0, mutedColor);
        }

        for (const MarkdownRelationReference& reference :
             entry.references) {
            QString detail = tr("第 %1 行 · %2")
                .arg(reference.line)
                .arg(reference.label);
            if (!reference.fragment.isEmpty()) {
                detail += tr(" · #%1").arg(reference.fragment);
            }
            if (!reference.resolved) {
                detail += tr(" · 未解析");
            }
            auto* occurrence = new QTreeWidgetItem(drawer);
            occurrence->setText(0, detail);
            const QString occurrencePath =
                this->occurrencePath(reference);
            occurrence->setIcon(
                0,
                reference.resolved ? linkIcon : unresolvedIcon);
            occurrence->setData(
                0, kOccurrencePathRole, occurrencePath);
            occurrence->setData(
                0, kOccurrenceFragmentRole,
                reference.fragment);
            occurrence->setData(
                0, kOccurrenceLineRole, reference.line);
            occurrence->setData(
                0, kOccurrenceBacklinkRole,
                m_direction == Direction::Backlinks);
            occurrence->setData(
                0, kOccurrenceResolvedRole,
                reference.resolved);
            if (m_direction == Direction::Backlinks
                && reference.resolved) {
                occurrence->setToolTip(
                    0,
                    tr("%1\n双击打开来源文件；右键可定位到第 %2 行或打开文件")
                        .arg(occurrencePath)
                        .arg(reference.line));
            } else if (reference.line > 0) {
                occurrence->setToolTip(
                    0,
                    reference.resolved
                        ? tr("单击定位到当前正文第 %1 行；双击打开目标文件")
                              .arg(reference.line)
                        : tr("目标文件不存在；单击仍可定位到当前正文第 %1 行")
                              .arg(reference.line));
            } else {
                occurrence->setToolTip(
                    0,
                    tr("右键查看更多操作"));
            }
            if (!reference.resolved) {
                occurrence->setForeground(0, mutedColor);
            }
        }
    }
    m_tree->collapseAll();
}

QString LinkRelationsPanel::occurrencePath(
    const MarkdownRelationReference& reference) const
{
    if (!reference.resolved) {
        return QString();
    }
    return m_direction == Direction::Backlinks
        ? reference.sourcePath : reference.targetPath;
}

void LinkRelationsPanel::updateEmptyState()
{
    const int count = entries().size();
    const int unresolved =
        m_direction == Direction::Outlinks
        ? m_result.unresolvedOutlinks() : 0;
    m_summaryLabel->setText(
        m_direction == Direction::Backlinks
        ? tr("%1 个反链").arg(count)
        : (unresolved > 0
               ? tr("%1 个出链 · %2 个未解析")
                     .arg(count).arg(unresolved)
               : tr("%1 个出链").arg(count)));

    if (count == 0) {
        m_emptyLabel->setText(
            m_direction == Direction::Backlinks
            ? tr("还没有其他笔记链接到当前文档。\n"
                 "可使用 [[当前笔记名]] 或 Markdown 相对链接建立反链。")
            : tr("当前文档还没有可解析的出链。\n"
                 "可使用 [[笔记名]] 或 Markdown 相对链接。"));
        m_stack->setCurrentWidget(m_emptyLabel);
        return;
    }
    m_stack->setCurrentWidget(
        m_viewMode == ViewMode::List
        ? static_cast<QWidget*>(m_tree)
        : m_stack->widget(1));
}

void LinkRelationsPanel::refreshIcons()
{
    const QColor color =
        palette().color(QPalette::Text);
    m_listButton->setIcon(Nebula::Icons::icon(
        QStringLiteral(
            "ic_fluent_text_bullet_list_ltr_20_regular"),
        17, color));
    m_graphButton->setIcon(Nebula::Icons::icon(
        QStringLiteral("ic_fluent_flowchart_20_regular"),
        17, color));
}
