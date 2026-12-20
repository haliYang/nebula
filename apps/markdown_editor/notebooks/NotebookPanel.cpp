#include "NotebookPanel.h"

#include "../HeadingTreeWidget.h"
#include "../document/DocumentTypes.h"

#include <nebula/icons/IconCatalog.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QMenu>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <algorithm>
#include <functional>

namespace {
constexpr int kNodeTypeRole = Qt::UserRole + 10;
constexpr int kPathRole = Qt::UserRole + 11;
constexpr auto kExpandedPathsKey =
    "notebookPanel/expandedPaths";
constexpr auto kExpansionStateSavedKey =
    "notebookPanel/expansionStateSaved";

QIcon themedIcon(const QString& name, int size)
{
    return Nebula::Icons::icon(
        name, size,
        DesignThemeManager::instance()->color(
            QStringLiteral("appTextMuted"),
            QColor(QStringLiteral("#9AA7B8"))));
}
} // namespace

NotebookPanel::NotebookPanel(QWidget* parent)
    : QWidget(parent)
    , m_actionBar(new QToolBar(this))
    , m_tree(new HeadingTreeWidget(this))
{
    m_actionBar->setObjectName(
        QStringLiteral("NotebookActionBar"));
    m_actionBar->setMovable(false);
    m_actionBar->setFloatable(false);
    m_actionBar->setIconSize(QSize(16, 16));
    m_actionBar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_actionBar->setSizePolicy(
        QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_actionBar->setFixedHeight(30);

    m_tree->setObjectName(QStringLiteral("NotebookTree"));
    m_tree->setHeaderHidden(true);
    m_tree->setIndentation(16);
    m_tree->setUniformRowHeights(true);
    m_tree->setAnimated(true);
    m_tree->setExpandsOnDoubleClick(false);
    m_tree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_tree->setTextElideMode(Qt::ElideRight);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);

    QSettings settings;
    m_hasSavedExpansionState =
        settings.value(
            QString::fromLatin1(kExpansionStateSavedKey),
            false).toBool();
    const QStringList savedExpandedPaths =
        settings.value(
            QString::fromLatin1(kExpandedPathsKey)).toStringList();
    for (const QString& path : savedExpandedPaths) {
        if (!path.isEmpty()) {
            m_expandedPaths.insert(QDir::cleanPath(path));
        }
    }

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* actionBarRow = new QWidget(this);
    actionBarRow->setObjectName(
        QStringLiteral("NotebookActionRow"));
    actionBarRow->setFixedHeight(30);
    auto* actionBarLayout = new QHBoxLayout(actionBarRow);
    actionBarLayout->setContentsMargins(0, 0, 0, 0);
    actionBarLayout->setSpacing(0);
    actionBarLayout->addStretch(1);
    actionBarLayout->addWidget(m_actionBar);
    actionBarLayout->addStretch(1);
    layout->addWidget(actionBarRow);
    layout->addWidget(m_tree, 1);

    connect(m_tree, &QTreeWidget::itemClicked, this,
            [this](QTreeWidgetItem* item, int) {
                if (!item) {
                    return;
                }
                const int type = item->data(0, kNodeTypeRole).toInt();
                const QString path =
                    item->data(0, kPathRole).toString();
                if (type == static_cast<int>(NodeType::Note)) {
                    emit openNoteRequested(path);
                }
            });
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this,
            [](QTreeWidgetItem* item, int) {
                if (!item) {
                    return;
                }
                const int type =
                    item->data(0, kNodeTypeRole).toInt();
                if (type == static_cast<int>(NodeType::Folder)
                    || type ==
                        static_cast<int>(NodeType::Notebook)) {
                    item->setExpanded(!item->isExpanded());
                }
            });
    connect(m_tree, &QTreeWidget::customContextMenuRequested,
            this, &NotebookPanel::showContextMenu);
    connect(m_tree, &QTreeWidget::itemExpanded, this,
            [this](QTreeWidgetItem* item) {
                setItemExpanded(item, true);
            });
    connect(m_tree, &QTreeWidget::itemCollapsed, this,
            [this](QTreeWidgetItem* item) {
                setItemExpanded(item, false);
            });
}

void NotebookPanel::setActions(
    const QVector<QAction*>& actions)
{
    m_actionBar->clear();
    for (QAction* action : actions) {
        if (!action) {
            continue;
        }
        m_actionBar->addAction(action);
        if (auto* button = qobject_cast<QToolButton*>(
                m_actionBar->widgetForAction(action))) {
            button->setToolButtonStyle(
                Qt::ToolButtonIconOnly);
            button->setAutoRaise(true);
            button->setAccessibleName(action->text());
            button->setToolTip(action->text());
        }
    }

    auto addTreeButton = [this](
                             const QString& objectName,
                             const QString& text,
                             const QString& iconName,
                             bool expanded) {
        auto* button = new QToolButton(m_actionBar);
        button->setObjectName(objectName);
        button->setText(text);
        button->setIcon(themedIcon(iconName, 16));
        button->setIconSize(QSize(16, 16));
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setAutoRaise(true);
        button->setAccessibleName(text);
        button->setToolTip(text);
        connect(button, &QToolButton::clicked, this,
                [this, expanded] { setAllExpanded(expanded); });
        m_actionBar->addWidget(button);
    };
    addTreeButton(
        QStringLiteral("NotebookCollapseAllButton"),
        tr("折叠全部节点"),
        QStringLiteral("ic_fluent_arrow_collapse_all_20_regular"),
        false);
    addTreeButton(
        QStringLiteral("NotebookExpandAllButton"),
        tr("展开全部节点"),
        QStringLiteral("ic_fluent_arrow_expand_all_20_regular"),
        true);
    m_actionBar->adjustSize();
    m_actionBar->updateGeometry();
}

QVector<NotebookPanel::TreeEntry> NotebookPanel::scanNotebooks(
    const QVector<NotebookInfo>& notebooks)
{
    std::function<QVector<TreeEntry>(const QDir&)> scanDirectory =
        [&](const QDir& directory) {
            QVector<TreeEntry> result;
            QFileInfoList entries = directory.entryInfoList(
                QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
                QDir::Name | QDir::IgnoreCase);
            std::sort(
                entries.begin(), entries.end(),
                [](const QFileInfo& left, const QFileInfo& right) {
                    if (left.isDir() != right.isDir()) {
                        return left.isDir();
                    }
                    return QString::compare(
                               left.fileName(), right.fileName(),
                               Qt::CaseInsensitive) < 0;
                });
            for (const QFileInfo& entry : entries) {
                if (entry.isHidden()) {
                    continue;
                }
                if (entry.isDir()) {
                    TreeEntry folder;
                    folder.name = entry.fileName();
                    folder.path = entry.absoluteFilePath();
                    folder.type = NodeType::Folder;
                    folder.children = scanDirectory(
                        QDir(entry.absoluteFilePath()));
                    result.append(folder);
                    continue;
                }
                if (!DocumentTypes::isSupportedPath(
                        entry.absoluteFilePath())) {
                    continue;
                }
                TreeEntry note;
                note.name = entry.fileName();
                note.path = entry.absoluteFilePath();
                note.type = NodeType::Note;
                result.append(note);
            }
            return result;
        };

    QVector<TreeEntry> result;
    for (const NotebookInfo& notebook : notebooks) {
        TreeEntry notebookEntry;
        notebookEntry.name = notebook.name;
        notebookEntry.path = notebook.rootPath;
        notebookEntry.type = NodeType::Notebook;
        notebookEntry.children =
            scanDirectory(QDir(notebook.rootPath));
        result.append(notebookEntry);
    }
    return result;
}

void NotebookPanel::applyTreeEntries(
    const QVector<TreeEntry>& entries,
    const QString& selectedPath)
{
    const QSignalBlocker blocker(m_tree);
    m_tree->clear();
    const QIcon notebookIcon = themedIcon(
        QStringLiteral("ic_fluent_notebook_20_regular"), 14);
    const QIcon folderIcon = themedIcon(
        QStringLiteral("ic_fluent_folder_20_regular"), 14);
    const QIcon markdownIcon = themedIcon(
        QStringLiteral("ic_fluent_document_markdown_20_regular"), 14);
    const QIcon documentIcon = themedIcon(
        QStringLiteral("ic_fluent_document_20_regular"), 14);
    const QIcon imageIcon = themedIcon(
        QStringLiteral("ic_fluent_image_20_regular"), 14);

    std::function<void(QTreeWidgetItem*, const QVector<TreeEntry>&)>
        addEntries = [&](QTreeWidgetItem* parent,
                         const QVector<TreeEntry>& children) {
            for (const TreeEntry& entry : children) {
                auto* item = parent
                    ? new QTreeWidgetItem(parent)
                    : new QTreeWidgetItem(m_tree);
                item->setText(0, entry.name);
                QIcon icon = documentIcon;
                DocumentWorkspace::Type noteType =
                    DocumentWorkspace::Type::Markdown;
                if (entry.type == NodeType::Notebook) {
                    icon = notebookIcon;
                } else if (entry.type == NodeType::Folder) {
                    icon = folderIcon;
                } else {
                    noteType =
                        DocumentTypes::fromPath(entry.path);
                    icon = DocumentTypes::isMarkdown(noteType)
                        ? markdownIcon
                        : (DocumentTypes::isImage(noteType)
                               ? imageIcon : documentIcon);
                }
                item->setIcon(0, icon);
                item->setData(
                    0, kNodeTypeRole,
                    static_cast<int>(entry.type));
                item->setData(0, kPathRole, entry.path);
                item->setToolTip(
                    0,
                    entry.type == NodeType::Note
                        ? tr("%1\n%2")
                              .arg(
                                  QDir::toNativeSeparators(entry.path),
                                  DocumentTypes::label(noteType))
                        : QDir::toNativeSeparators(entry.path));
                addEntries(item, entry.children);
            }
        };
    addEntries(nullptr, entries);

    std::function<void(QTreeWidgetItem*)> restoreState =
        [&](QTreeWidgetItem* item) {
            const QString path =
                item->data(0, kPathRole).toString();
            item->setExpanded(
                !m_hasSavedExpansionState
                    ? (item->parent() == nullptr
                       || item->parent()->parent() == nullptr)
                    : m_expandedPaths.contains(
                          QDir::cleanPath(path)));
            for (int index = 0; index < item->childCount(); ++index) {
                restoreState(item->child(index));
            }
        };
    for (int index = 0; index < m_tree->topLevelItemCount(); ++index) {
        restoreState(m_tree->topLevelItem(index));
    }
    if (!selectedPath.isEmpty()) {
        selectPath(selectedPath);
    }
    captureExpansionState();
    m_hasSavedExpansionState = true;
    saveExpansionState();
}

void NotebookPanel::refresh(
    const QVector<NotebookInfo>& notebooks)
{
    ++m_refreshSerial;
    if (m_tree->topLevelItemCount() > 0) {
        captureExpansionState();
        m_hasSavedExpansionState = true;
    }
    const QString selectedPath = m_tree->currentItem()
        ? m_tree->currentItem()->data(0, kPathRole).toString()
        : QString();
    applyTreeEntries(scanNotebooks(notebooks), selectedPath);
}

void NotebookPanel::refreshAsync(
    const QVector<NotebookInfo>& notebooks)
{
    if (m_tree->topLevelItemCount() > 0) {
        captureExpansionState();
        m_hasSavedExpansionState = true;
    }
    const QString selectedPath = m_tree->currentItem()
        ? m_tree->currentItem()->data(0, kPathRole).toString()
        : QString();

    const quint64 serial = ++m_refreshSerial;
    auto* watcher = new QFutureWatcher<QVector<TreeEntry>>(this);
    m_refreshWatcher = watcher;
    connect(
        watcher, &QFutureWatcher<QVector<TreeEntry>>::finished,
        this, [this, watcher, serial, selectedPath] {
            if (serial == m_refreshSerial && !watcher->isCanceled()) {
                applyTreeEntries(watcher->result(), selectedPath);
            }
            if (m_refreshWatcher == watcher) {
                m_refreshWatcher = nullptr;
            }
            watcher->deleteLater();
        });
    watcher->setFuture(QtConcurrent::run(
        [notebooks] { return scanNotebooks(notebooks); }));
}

QString NotebookPanel::selectedDirectory(
    const QString& fallback) const
{
    QString path;
    if (QTreeWidgetItem* item = m_tree->currentItem()) {
        path = item->data(0, kPathRole).toString();
    }
    if (path.isEmpty()) {
        path = fallback;
    }
    const QFileInfo info(path);
    return info.isFile() ? info.absolutePath() : info.absoluteFilePath();
}

void NotebookPanel::selectPath(const QString& path)
{
    if (QTreeWidgetItem* item = findPath(path)) {
        m_tree->setCurrentItem(item);
        m_tree->scrollToItem(item);
    }
}

QTreeWidgetItem* NotebookPanel::findPath(
    const QString& path) const
{
    std::function<QTreeWidgetItem*(QTreeWidgetItem*)> find =
        [&](QTreeWidgetItem* item) -> QTreeWidgetItem* {
            if (item->data(0, kPathRole).toString() == path) {
                return item;
            }
            for (int index = 0; index < item->childCount(); ++index) {
                if (QTreeWidgetItem* found = find(item->child(index))) {
                    return found;
                }
            }
            return nullptr;
        };
    for (int index = 0; index < m_tree->topLevelItemCount(); ++index) {
        if (QTreeWidgetItem* found =
                find(m_tree->topLevelItem(index))) {
            return found;
        }
    }
    return nullptr;
}

void NotebookPanel::captureExpansionState()
{
    m_expandedPaths.clear();
    std::function<void(QTreeWidgetItem*)> collectExpanded =
        [&](QTreeWidgetItem* item) {
            if (item->childCount() > 0 && item->isExpanded()) {
                const QString path =
                    item->data(0, kPathRole).toString();
                if (!path.isEmpty()) {
                    m_expandedPaths.insert(
                        QDir::cleanPath(path));
                }
            }
            for (int index = 0; index < item->childCount(); ++index) {
                collectExpanded(item->child(index));
            }
        };
    for (int index = 0; index < m_tree->topLevelItemCount(); ++index) {
        collectExpanded(m_tree->topLevelItem(index));
    }
}

void NotebookPanel::saveExpansionState()
{
    QStringList paths;
    paths.reserve(m_expandedPaths.size());
    for (const QString& path : m_expandedPaths) {
        paths.append(path);
    }
    paths.sort(Qt::CaseInsensitive);

    QSettings settings;
    settings.setValue(
        QString::fromLatin1(kExpandedPathsKey), paths);
    settings.setValue(
        QString::fromLatin1(kExpansionStateSavedKey), true);
    settings.sync();
}

void NotebookPanel::setItemExpanded(
    QTreeWidgetItem* item, bool expanded)
{
    if (!item || item->childCount() == 0) {
        return;
    }
    const QString path =
        item->data(0, kPathRole).toString();
    if (path.isEmpty()) {
        return;
    }
    const QString cleanPath = QDir::cleanPath(path);
    if (expanded) {
        m_expandedPaths.insert(cleanPath);
    } else {
        m_expandedPaths.remove(cleanPath);
    }
    m_hasSavedExpansionState = true;
    saveExpansionState();
}

void NotebookPanel::setAllExpanded(bool expanded)
{
    {
        const QSignalBlocker blocker(m_tree);
        if (expanded) {
            m_tree->expandAll();
        } else {
            m_tree->collapseAll();
        }
    }
    captureExpansionState();
    m_hasSavedExpansionState = true;
    saveExpansionState();
}

void NotebookPanel::showContextMenu(const QPoint& position)
{
    QTreeWidgetItem* item = m_tree->itemAt(position);
    if (!item) {
        return;
    }
    m_tree->setCurrentItem(item);
    const auto type =
        static_cast<NodeType>(item->data(0, kNodeTypeRole).toInt());
    const QString path =
        item->data(0, kPathRole).toString();
    if (path.isEmpty()) {
        return;
    }

    QMenu menu(m_tree);
    if (type == NodeType::Notebook
        || type == NodeType::Folder) {
        menu.addAction(tr("新建文件夹"), this,
                       &NotebookPanel::createFolderRequested);
        menu.addAction(tr("新建笔记"), this,
                       &NotebookPanel::createNoteRequested);
        menu.addAction(tr("导入笔记..."), this,
                       &NotebookPanel::importNotesRequested);
        menu.addAction(tr("导入文件夹..."), this,
                       &NotebookPanel::importFolderRequested);
        menu.addSeparator();
        menu.addAction(tr("在资源管理器中打开"), this,
                       [this, path] {
                           emit openLocationRequested(path);
                       });
        if (type == NodeType::Notebook) {
            menu.addAction(tr("刷新"), this,
                           &NotebookPanel::refreshRequested);
        }
        menu.addSeparator();
    } else {
        menu.addAction(tr("打开"), this, [this, path] {
            emit openNoteRequested(path);
        });
        menu.addAction(tr("在资源管理器中显示"), this,
                       [this, path] {
                           emit openLocationRequested(
                               QFileInfo(path).absolutePath());
                       });
        menu.addSeparator();
    }
    menu.addAction(tr("重命名"), this, [this, path, type] {
        emit renameRequested(path, type);
    });
    menu.addAction(tr("删除"), this, [this, path, type] {
        emit deleteRequested(path, type);
    });
    menu.exec(m_tree->viewport()->mapToGlobal(position));
}
