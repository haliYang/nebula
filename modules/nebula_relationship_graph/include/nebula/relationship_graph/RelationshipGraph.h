#pragma once

#include <QColor>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QLabel;
class QToolButton;

namespace Nebula::RelationshipGraph {

struct Node
{
    QString id;
    QString title;
    QString path;
    QStringList aliases;
    int depth = 0;
    int degree = 0;
    bool current = false;
};

struct Edge
{
    QString from;
    QString to;
};

struct Snapshot
{
    QVector<Node> nodes;
    QVector<Edge> edges;
    QString centerId;
    int scannedNotes = 0;
};

class Builder final
{
public:
    static Snapshot scan(const QStringList& rootPaths);
    static Snapshot build(
        const QStringList& rootPaths,
        const QString& currentPath,
        int maxDepth = 2,
        int maxNodes = 80);
};

class GraphView;

class GraphWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit GraphWidget(QWidget* parent = nullptr);

    void setRootPaths(const QStringList& rootPaths);
    void refresh(const QString& currentPath = QString());
    Snapshot snapshot() const;

signals:
    void noteActivated(const QString& path);

protected:
    void changeEvent(QEvent* event) override;

private:
    void rebuildScene();
    void updateEmptyState();
    QColor pageBackground() const;
    QColor cardBackground() const;
    QColor textColor() const;
    QColor mutedColor() const;
    QColor accentColor() const;
    QColor borderColor() const;

    QStringList m_rootPaths;
    QString m_currentPath;
    Snapshot m_snapshot;
    GraphView* m_view = nullptr;
    QLabel* m_summaryLabel = nullptr;
    QLabel* m_emptyLabel = nullptr;
    QToolButton* m_refreshButton = nullptr;
};

} // namespace Nebula::RelationshipGraph
