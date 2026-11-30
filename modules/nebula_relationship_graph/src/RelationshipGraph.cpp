#include <nebula/relationship_graph/RelationshipGraph.h>

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGraphicsObject>
#include <QGraphicsPathItem>
#include <QGraphicsScene>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsSimpleTextItem>
#include <QGraphicsView>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QQueue>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSet>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace Nebula::RelationshipGraph {
namespace {

constexpr qint64 kMaximumScannedBytes = 4 * 1024 * 1024;

QString normalizedPath(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    return QDir::cleanPath(
        QDir::fromNativeSeparators(
            canonical.isEmpty()
                ? info.absoluteFilePath() : canonical));
}

QString pathKey(const QString& path)
{
    const QString normalized = normalizedPath(path);
#ifdef Q_OS_WIN
    return normalized.toLower();
#else
    return normalized;
#endif
}

QString aliasKey(const QString& value)
{
    QString result = QDir::fromNativeSeparators(value).trimmed();
    while (result.startsWith(QLatin1Char('/'))) {
        result.remove(0, 1);
    }
    const int dot = result.lastIndexOf(QLatin1Char('.'));
    const QString suffix = QFileInfo(result).suffix().toLower();
    if (dot > 0
        && (suffix == QStringLiteral("md")
            || suffix == QStringLiteral("markdown")
            || suffix == QStringLiteral("mdown"))) {
        result.truncate(dot);
    }
#ifdef Q_OS_WIN
    result = result.toLower();
#endif
    return result;
}

bool isMarkdownPath(const QString& path)
{
    const QString suffix =
        QFileInfo(path).suffix().toLower();
    return suffix == QStringLiteral("md")
        || suffix == QStringLiteral("markdown")
        || suffix == QStringLiteral("mdown");
}

QString readDocument(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.read(kMaximumScannedBytes));
}

QString documentTitle(
    const QString& path, const QString& content)
{
    static const QRegularExpression heading(
        QStringLiteral("^\\s{0,3}#{1,6}\\s+(.+?)\\s*#*\\s*$"),
        QRegularExpression::MultilineOption);
    const QRegularExpressionMatch match = heading.match(content);
    if (match.hasMatch()) {
        return match.captured(1).trimmed();
    }
    return QFileInfo(path).completeBaseName();
}

QString decodedLinkTarget(QString target)
{
    target = target.trimmed();
    if (target.startsWith(QLatin1Char('<'))
        && target.endsWith(QLatin1Char('>'))) {
        target = target.mid(1, target.size() - 2);
    }
    target = target.section(QLatin1Char('#'), 0, 0);
    target = target.section(QLatin1Char('?'), 0, 0);
    return QUrl::fromPercentEncoding(target.toUtf8()).trimmed();
}

bool isExternalTarget(const QString& target)
{
    const QString lower = target.toLower();
    return lower.startsWith(QStringLiteral("http:"))
        || lower.startsWith(QStringLiteral("https:"))
        || lower.startsWith(QStringLiteral("mailto:"))
        || lower.startsWith(QStringLiteral("data:"))
        || lower.startsWith(QStringLiteral("qrc:"))
        || lower.startsWith(QStringLiteral("file:"));
}

QString resolvePathTarget(
    const QString& sourcePath,
    const QString& target,
    const QHash<QString, QString>& byPath)
{
    QString cleanTarget = decodedLinkTarget(target);
    if (cleanTarget.isEmpty() || isExternalTarget(cleanTarget)) {
        return QString();
    }
    QFileInfo targetInfo(cleanTarget);
    if (targetInfo.isAbsolute()) {
        return byPath.value(pathKey(cleanTarget));
    }

    const QDir sourceDir =
        QFileInfo(sourcePath).absoluteDir();
    QString candidate = QDir::cleanPath(
        sourceDir.absoluteFilePath(cleanTarget));
    if (const QString known = byPath.value(pathKey(candidate));
        !known.isEmpty()) {
        return known;
    }
    if (targetInfo.suffix().isEmpty()) {
        for (const QString& suffix :
             {QStringLiteral(".md"),
              QStringLiteral(".markdown"),
              QStringLiteral(".mdown")}) {
            const QString withSuffix =
                pathKey(candidate + suffix);
            if (byPath.contains(withSuffix)) {
                return byPath.value(withSuffix);
            }
        }
    }
    return QString();
}

QString resolveWikiTarget(
    const QString& sourcePath,
    const QString& target,
    const QHash<QString, QString>& byAlias,
    const QHash<QString, QString>& byPath)
{
    QString cleanTarget = decodedLinkTarget(target);
    if (cleanTarget.isEmpty()) {
        return QString();
    }
    if (cleanTarget.contains(QLatin1Char('/'))
        || cleanTarget.contains(QLatin1Char('\\'))) {
        const QString pathMatch = resolvePathTarget(
            sourcePath, cleanTarget, byPath);
        if (!pathMatch.isEmpty()) {
            return pathMatch;
        }
    }
    const QString exactAlias =
        byAlias.value(aliasKey(cleanTarget));
    if (!exactAlias.isEmpty()) {
        return exactAlias;
    }
    cleanTarget.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const int slash = cleanTarget.lastIndexOf(QLatin1Char('/'));
    return slash >= 0
        ? byAlias.value(aliasKey(cleanTarget.mid(slash + 1)))
        : QString();
}

QStringList scanMarkdownFiles(
    const QStringList& rootPaths)
{
    QSet<QString> keys;
    QStringList paths;
    for (const QString& rootPath : rootPaths) {
        const QFileInfo rootInfo(rootPath);
        if (!rootInfo.exists() || !rootInfo.isDir()) {
            continue;
        }
        QDirIterator iterator(
            rootInfo.absoluteFilePath(),
            QDir::Files | QDir::NoDotAndDotDot,
            QDirIterator::Subdirectories);
        while (iterator.hasNext()) {
            const QString path = iterator.next();
            if (!isMarkdownPath(path)) {
                continue;
            }
            const QFileInfo fileInfo(path);
            if (fileInfo.size() > kMaximumScannedBytes) {
                continue;
            }
            const QString normalized = normalizedPath(path);
            const QString key = pathKey(normalized);
            if (!key.isEmpty() && !keys.contains(key)) {
                keys.insert(key);
                paths.append(normalized);
            }
        }
    }
    std::sort(paths.begin(), paths.end(),
              [](const QString& left, const QString& right) {
        return QString::localeAwareCompare(left, right) < 0;
    });
    return paths;
}

} // namespace

Snapshot Builder::scan(const QStringList& rootPaths)
{
    Snapshot result;
    const QStringList paths =
        scanMarkdownFiles(rootPaths);
    result.scannedNotes = paths.size();

    QHash<QString, QString> byPath;
    QHash<QString, QString> byAlias;
    QVector<QString> contents;
    contents.reserve(paths.size());

    for (const QString& path : paths) {
        const QString content = readDocument(path);
        const QString title = documentTitle(path, content);
        Node node;
        node.id = pathKey(path);
        node.title = title;
        node.path = path;
        node.aliases = QStringList{
            title,
            QFileInfo(path).completeBaseName(),
            QFileInfo(path).fileName(),
            QDir(QFileInfo(path).absolutePath())
                .relativeFilePath(path)};
        node.aliases.removeDuplicates();
        result.nodes.append(node);
        contents.append(content);
        byPath.insert(node.id, node.id);
        for (const QString& alias : node.aliases) {
            const QString key = aliasKey(alias);
            if (!key.isEmpty() && !byAlias.contains(key)) {
                byAlias.insert(key, node.id);
            }
        }
    }

    QSet<QString> edgeKeys;
    static const QRegularExpression wikiPattern(
        QStringLiteral("\\[\\[([^\\]\\n]+)\\]\\]"));
    static const QRegularExpression markdownPattern(
        QStringLiteral("(?<!!)\\[[^\\]\\n]*\\]\\(([^)\\s]+)"));
    for (int index = 0; index < paths.size(); ++index) {
        const QString sourceId = result.nodes.at(index).id;
        const QString& content = contents.at(index);
        QRegularExpressionMatchIterator wikiMatches =
            wikiPattern.globalMatch(content);
        while (wikiMatches.hasNext()) {
            const QRegularExpressionMatch match =
                wikiMatches.next();
            QString target =
                match.captured(1).section(QLatin1Char('|'), 0, 0);
            const QString targetId = resolveWikiTarget(
                paths.at(index), target, byAlias, byPath);
            const QString edgeKey =
                sourceId + QLatin1Char('\n') + targetId;
            if (targetId.isEmpty() || targetId == sourceId
                || edgeKeys.contains(edgeKey)) {
                continue;
            }
            edgeKeys.insert(edgeKey);
            result.edges.append({sourceId, targetId});
        }
        QRegularExpressionMatchIterator markdownMatches =
            markdownPattern.globalMatch(content);
        while (markdownMatches.hasNext()) {
            const QRegularExpressionMatch match =
                markdownMatches.next();
            const QString targetId = resolvePathTarget(
                paths.at(index), match.captured(1), byPath);
            const QString edgeKey =
                sourceId + QLatin1Char('\n') + targetId;
            if (targetId.isEmpty() || targetId == sourceId
                || edgeKeys.contains(edgeKey)) {
                continue;
            }
            edgeKeys.insert(edgeKey);
            result.edges.append({sourceId, targetId});
        }
    }
    return result;
}

Snapshot Builder::build(
    const QStringList& rootPaths,
    const QString& currentPath,
    int maxDepth,
    int maxNodes)
{
    Snapshot full = scan(rootPaths);
    const QString centerId = pathKey(currentPath);
    if (centerId.isEmpty()
        || std::none_of(
            full.nodes.cbegin(), full.nodes.cend(),
            [&centerId](const Node& node) {
                return node.id == centerId;
            })) {
        if (maxNodes > 0 && full.nodes.size() > maxNodes) {
            QSet<QString> selected;
            for (int index = 0; index < maxNodes; ++index) {
                selected.insert(full.nodes.at(index).id);
            }
            QVector<Node> nodes;
            for (const Node& node : full.nodes) {
                if (selected.contains(node.id)) {
                    nodes.append(node);
                }
            }
            QVector<Edge> edges;
            for (const Edge& edge : full.edges) {
                if (selected.contains(edge.from)
                    && selected.contains(edge.to)) {
                    edges.append(edge);
                }
            }
            full.nodes = nodes;
            full.edges = edges;
        }
        return full;
    }

    QHash<QString, QVector<QString>> adjacency;
    for (const Edge& edge : full.edges) {
        adjacency[edge.from].append(edge.to);
        adjacency[edge.to].append(edge.from);
    }
    QHash<QString, int> depths;
    QQueue<QString> queue;
    depths.insert(centerId, 0);
    queue.enqueue(centerId);
    while (!queue.isEmpty()) {
        const QString current = queue.dequeue();
        const int depth = depths.value(current);
        if (depth >= maxDepth) {
            continue;
        }
        for (const QString& next : adjacency.value(current)) {
            if (depths.contains(next)
                || (maxNodes > 0 && depths.size() >= maxNodes)) {
                continue;
            }
            depths.insert(next, depth + 1);
            queue.enqueue(next);
        }
    }

    Snapshot result;
    result.scannedNotes = full.scannedNotes;
    result.centerId = centerId;
    for (const Node& node : full.nodes) {
        if (!depths.contains(node.id)) {
            continue;
        }
        Node visible = node;
        visible.depth = depths.value(node.id);
        visible.current = node.id == centerId;
        result.nodes.append(visible);
    }
    QHash<QString, int> degrees;
    for (const Edge& edge : full.edges) {
        if (!depths.contains(edge.from)
            || !depths.contains(edge.to)) {
            continue;
        }
        result.edges.append(edge);
        ++degrees[edge.from];
        ++degrees[edge.to];
    }
    for (Node& node : result.nodes) {
        node.degree = degrees.value(node.id);
    }
    return result;
}

class GraphNodeItem final : public QGraphicsObject
{
public:
    GraphNodeItem(
        const Node& node,
        QColor background,
        QColor text,
        QColor muted,
        QColor accent,
        QColor border,
        std::function<void(const QString&)> activate)
        : m_node(node)
        , m_background(std::move(background))
        , m_text(std::move(text))
        , m_muted(std::move(muted))
        , m_accent(std::move(accent))
        , m_border(std::move(border))
        , m_activate(std::move(activate))
    {
        setAcceptHoverEvents(true);
        setCursor(Qt::PointingHandCursor);
    }

    QRectF boundingRect() const override
    {
        return QRectF(-78, -27, 156, 54);
    }

    void paint(
        QPainter* painter,
        const QStyleOptionGraphicsItem*,
        QWidget*) override
    {
        painter->setRenderHint(QPainter::Antialiasing);
        QColor fill = m_background;
        if (m_hovered || m_node.current) {
            fill = m_accent;
            fill.setAlpha(m_node.current ? 50 : 32);
        }
        painter->setBrush(fill);
        painter->setPen(QPen(
            m_node.current || m_hovered
                ? m_accent : m_border,
            m_node.current ? 2.0 : 1.0));
        painter->drawRoundedRect(boundingRect(), 8, 8);

        QFont titleFont = painter->font();
        titleFont.setBold(m_node.current);
        titleFont.setPointSizeF(9.5);
        painter->setFont(titleFont);
        painter->setPen(m_text);
        const QRectF titleRect(-66, -20, 132, 22);
        painter->drawText(
            titleRect, Qt::AlignLeft | Qt::AlignVCenter,
            painter->fontMetrics().elidedText(
                m_node.title, Qt::ElideRight,
                static_cast<int>(titleRect.width())));

        QFont detailFont = painter->font();
        detailFont.setBold(false);
        detailFont.setPointSizeF(8.0);
        painter->setFont(detailFont);
        painter->setPen(m_muted);
        painter->drawText(
            QRectF(-66, 3, 132, 17),
            Qt::AlignLeft | Qt::AlignVCenter,
            m_node.current
                ? QObject::tr("当前笔记 · %1 条关系").arg(m_node.degree)
                : QObject::tr("%1 条关系").arg(m_node.degree));
    }

    void hoverEnterEvent(QGraphicsSceneHoverEvent* event) override
    {
        m_hovered = true;
        update();
        QGraphicsObject::hoverEnterEvent(event);
    }

    void hoverLeaveEvent(QGraphicsSceneHoverEvent* event) override
    {
        m_hovered = false;
        update();
        QGraphicsObject::hoverLeaveEvent(event);
    }

    void mousePressEvent(QGraphicsSceneMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && m_activate
            && !m_node.path.isEmpty()) {
            m_activate(m_node.path);
            event->accept();
            return;
        }
        QGraphicsObject::mousePressEvent(event);
    }

private:
    Node m_node;
    QColor m_background;
    QColor m_text;
    QColor m_muted;
    QColor m_accent;
    QColor m_border;
    std::function<void(const QString&)> m_activate;
    bool m_hovered = false;
};

class GraphView final : public QGraphicsView
{
public:
    explicit GraphView(QWidget* parent = nullptr)
        : QGraphicsView(parent)
    {
        setObjectName(QStringLiteral("RelationshipGraphView"));
        setRenderHints(
            QPainter::Antialiasing
            | QPainter::TextAntialiasing);
        setDragMode(QGraphicsView::NoDrag);
        setCursor(Qt::OpenHandCursor);
        setTransformationAnchor(
            QGraphicsView::AnchorUnderMouse);
        setResizeAnchor(QGraphicsView::AnchorViewCenter);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    }

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (dynamic_cast<GraphNodeItem*>(
                itemAt(event->pos()))) {
            QGraphicsView::mousePressEvent(event);
            return;
        }
        if (event->button() == Qt::LeftButton
            || event->button() == Qt::MiddleButton) {
            m_panning = true;
            m_panStart = event->pos();
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        QGraphicsView::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (!m_panning) {
            QGraphicsView::mouseMoveEvent(event);
            return;
        }
        const QPoint delta = event->pos() - m_panStart;
        m_panStart = event->pos();
        horizontalScrollBar()->setValue(
            horizontalScrollBar()->value() - delta.x());
        verticalScrollBar()->setValue(
            verticalScrollBar()->value() - delta.y());
        event->accept();
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (m_panning) {
            m_panning = false;
            setCursor(Qt::OpenHandCursor);
            event->accept();
            return;
        }
        QGraphicsView::mouseReleaseEvent(event);
    }

    void wheelEvent(QWheelEvent* event) override
    {
        const qreal factor =
            event->angleDelta().y() > 0 ? 1.12 : 0.89;
        const qreal next = m_zoom * factor;
        if (next >= 0.35 && next <= 2.6) {
            m_zoom = next;
            scale(factor, factor);
        }
        event->accept();
    }

private:
    qreal m_zoom = 1.0;
    QPoint m_panStart;
    bool m_panning = false;
};

GraphWidget::GraphWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("RelationshipGraphPage"));
    setAutoFillBackground(false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* header = new QWidget(this);
    header->setObjectName(
        QStringLiteral("RelationshipGraphHeader"));
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(16, 8, 12, 8);
    headerLayout->setSpacing(12);
    auto* title = new QLabel(tr("关系图谱"), header);
    title->setObjectName(
        QStringLiteral("RelationshipGraphTitle"));
    m_summaryLabel = new QLabel(tr("正在扫描笔记关系..."), header);
    m_summaryLabel->setObjectName(
        QStringLiteral("RelationshipGraphSummary"));
    m_refreshButton = new QToolButton(header);
    m_refreshButton->setObjectName(
        QStringLiteral("RelationshipGraphRefresh"));
    m_refreshButton->setText(tr("刷新"));
    m_refreshButton->setToolTip(tr("重新扫描笔记本关系"));
    m_refreshButton->setAutoRaise(true);
    headerLayout->addWidget(title);
    headerLayout->addWidget(m_summaryLabel, 1);
    headerLayout->addWidget(m_refreshButton);
    layout->addWidget(header);

    m_view = new GraphView(this);
    m_view->setScene(new QGraphicsScene(m_view));
    layout->addWidget(m_view, 1);

    m_emptyLabel = new QLabel(
        tr("当前笔记暂无可显示的关系。\n"
           "使用 [[笔记名]] 或 Markdown 相对链接建立关联。"),
        this);
    m_emptyLabel->setObjectName(
        QStringLiteral("RelationshipGraphEmpty"));
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setWordWrap(true);
    layout->addWidget(m_emptyLabel, 1);

    connect(m_refreshButton, &QToolButton::clicked,
            this, [this] { refresh(m_currentPath); });
    rebuildScene();
}

void GraphWidget::setRootPaths(const QStringList& rootPaths)
{
    m_rootPaths = rootPaths;
}

void GraphWidget::refresh(const QString& currentPath)
{
    if (!currentPath.isEmpty()) {
        m_currentPath = currentPath;
    }
    m_snapshot = Builder::build(
        m_rootPaths, m_currentPath, 2, 80);
    rebuildScene();
}

Snapshot GraphWidget::snapshot() const
{
    return m_snapshot;
}

QColor GraphWidget::pageBackground() const
{
    return palette().color(QPalette::Base);
}

QColor GraphWidget::cardBackground() const
{
    const QColor background = pageBackground();
    return background.lightnessF() < 0.5
        ? background.lighter(125) : background.darker(105);
}

QColor GraphWidget::textColor() const
{
    return palette().color(QPalette::Text);
}

QColor GraphWidget::mutedColor() const
{
    QColor color = textColor();
    color.setAlpha(155);
    return color;
}

QColor GraphWidget::accentColor() const
{
    return palette().color(QPalette::Highlight);
}

QColor GraphWidget::borderColor() const
{
    return palette().color(QPalette::Mid);
}

void GraphWidget::rebuildScene()
{
    QGraphicsScene* scene = m_view->scene();
    scene->clear();
    scene->setBackgroundBrush(Qt::transparent);

    const auto activate = [this](const QString& path) {
        emit noteActivated(path);
    };
    QHash<QString, QPointF> positions;
    QVector<Node> centerNodes;
    QHash<int, QVector<Node>> layers;
    for (const Node& node : m_snapshot.nodes) {
        if (node.current) {
            centerNodes.append(node);
        } else {
            layers[node.depth].append(node);
        }
    }
    if (centerNodes.isEmpty() && !m_snapshot.nodes.isEmpty()) {
        centerNodes.append(m_snapshot.nodes.first());
    }
    if (!centerNodes.isEmpty()) {
        positions.insert(centerNodes.first().id, QPointF(0, 0));
    }
    for (auto it = layers.cbegin(); it != layers.cend(); ++it) {
        constexpr qreal kPi = 3.14159265358979323846;
        const int depth = qMax(1, it.key());
        const QVector<Node>& nodes = it.value();
        const qreal radius = 185.0 * depth;
        const qreal depthOffset = (depth - 1) * (kPi / 7.0);
        for (int index = 0; index < nodes.size(); ++index) {
            const qreal angle =
                (2.0 * kPi * index / qMax(1, nodes.size()))
                - (kPi / 2.0) + depthOffset;
            positions.insert(
                nodes.at(index).id,
                QPointF(
                    std::cos(angle) * radius,
                    std::sin(angle) * radius));
        }
    }

    const QColor edgeColor = borderColor();
    for (const Edge& edge : m_snapshot.edges) {
        if (!positions.contains(edge.from)
            || !positions.contains(edge.to)) {
            continue;
        }
        QPainterPath path(positions.value(edge.from));
        path.lineTo(positions.value(edge.to));
        auto* item = scene->addPath(
            path, QPen(edgeColor, 1.2));
        item->setZValue(-1);
    }
    for (const Node& node : m_snapshot.nodes) {
        if (!positions.contains(node.id)) {
            continue;
        }
        auto* item = new GraphNodeItem(
            node, cardBackground(), textColor(),
            mutedColor(), accentColor(), borderColor(),
            activate);
        item->setData(0, node.path);
        item->setToolTip(node.path);
        item->setPos(positions.value(node.id));
        scene->addItem(item);
    }

    updateEmptyState();
    const int visibleNodes = m_snapshot.nodes.size();
    const int visibleEdges = m_snapshot.edges.size();
    m_summaryLabel->setText(
        tr("已扫描 %1 个笔记 · 当前显示 %2 个节点、%3 条关系")
            .arg(m_snapshot.scannedNotes)
            .arg(visibleNodes)
            .arg(visibleEdges));
    QTimer::singleShot(0, m_view, [this] {
        m_view->resetTransform();
        if (!m_snapshot.nodes.isEmpty()) {
            m_view->fitInView(
                m_view->scene()->itemsBoundingRect()
                    .adjusted(-60, -60, 60, 60),
                Qt::KeepAspectRatio);
        }
    });
}

void GraphWidget::updateEmptyState()
{
    const bool empty = m_snapshot.nodes.isEmpty();
    m_emptyLabel->setVisible(empty);
    m_view->setVisible(!empty);
}

void GraphWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange) {
        rebuildScene();
    }
}

} // namespace Nebula::RelationshipGraph
