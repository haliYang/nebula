#pragma once

#include <QColor>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QVector>
#include <QWidget>

#include <functional>

class QLabel;
class QToolButton;

namespace Nebula::RelationshipGraph {

namespace WikiLink {

struct Reference
{
    QString target;
    QString label;
    QString fragment;
    int start = 0;
    int length = 0;
};

QVector<Reference> parse(const QString& markdown);
QString renderAsMarkdownLinks(const QString& markdown);
QString linkUrl(const QString& target);
bool decodeUrl(
    const QUrl& url,
    QString* target,
    QString* fragment = nullptr);
QString resolve(
    const QString& sourcePath,
    const QString& target,
    const QStringList& rootPaths);

} // namespace WikiLink

namespace MarkdownLink {

struct Reference
{
    QString label;
    QString target;
    int start = 0;
    int length = 0;
};

QVector<Reference> parse(const QString& markdown);
QString resolveLocalPath(
    const QString& sourcePath,
    const QString& target,
    QString* fragment = nullptr);

} // namespace MarkdownLink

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
    using CancelPredicate = std::function<bool()>;

    static Snapshot scan(
        const QStringList& rootPaths,
        const CancelPredicate& cancelled = CancelPredicate());
    static Snapshot build(
        const QStringList& rootPaths,
        const QString& currentPath,
        int maxDepth = 2,
        int maxNodes = 80,
        const CancelPredicate& cancelled = CancelPredicate());
};

class GraphView;

class GraphWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit GraphWidget(QWidget* parent = nullptr);

    void setRootPaths(const QStringList& rootPaths);
    void refresh(const QString& currentPath = QString());
    void applySnapshot(
        const Snapshot& snapshot,
        const QString& currentPath);
    void setLoading(bool loading);
    Snapshot snapshot() const;

signals:
    void noteActivated(const QString& path);
    void webPreviewRequested();
    void refreshRequested(const QString& currentPath);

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
    QToolButton* m_webPreviewButton = nullptr;
    bool m_loading = false;
};

} // namespace Nebula::RelationshipGraph
