#pragma once

#include "MarkdownRelations.h"

#include <QWidget>

class QLabel;
class QStackedWidget;
class QToolButton;
class QTimer;
class QTreeWidget;
class QTreeWidgetItem;
class RelationGraphWidget;

class LinkRelationsPanel final : public QWidget
{
    Q_OBJECT

public:
    enum class Direction {
        Backlinks,
        Outlinks
    };
    Q_ENUM(Direction)

    explicit LinkRelationsPanel(
        Direction direction,
        QWidget* parent = nullptr);

    Direction direction() const;
    void setLoading(
        const QString& path = QString(),
        const QString& title = QString());
    void setRelations(const MarkdownRelationsResult& result);

signals:
    void referenceActivated(
        const QString& path,
        const QString& fragment,
        int line,
        bool backlink);
    void fileOpenRequested(const QString& path);
    void revealPathRequested(const QString& path);

protected:
    void changeEvent(QEvent* event) override;

private:
    enum class ViewMode {
        List,
        Graph
    };

    const QVector<MarkdownRelationEntry>& entries() const;
    void setViewMode(ViewMode mode);
    void rebuildTree();
    void updateEmptyState();
    void refreshIcons();
    QString occurrencePath(
        const MarkdownRelationReference& reference) const;

    Direction m_direction = Direction::Outlinks;
    ViewMode m_viewMode = ViewMode::List;
    MarkdownRelationsResult m_result;

    QLabel* m_summaryLabel = nullptr;
    QLabel* m_emptyLabel = nullptr;
    QToolButton* m_listButton = nullptr;
    QToolButton* m_graphButton = nullptr;
    QStackedWidget* m_stack = nullptr;
    QTreeWidget* m_tree = nullptr;
    RelationGraphWidget* m_graph = nullptr;
    QTimer* m_clickTimer = nullptr;
    QString m_pendingClickPath;
    QString m_pendingClickFragment;
    int m_pendingClickLine = 0;
    bool m_pendingClickBacklink = false;
    bool m_treeNeedsRebuild = true;
};
