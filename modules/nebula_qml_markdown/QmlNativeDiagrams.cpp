#include "QmlNativeDiagrams.h"

#include <QHash>
#include <QQueue>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <functional>

namespace {
struct ParsedNode {
    QString id;
    QString label;
    QString shape;
    bool valid = false;
};

struct FlowNode {
    QString id;
    QString label;
    QString shape;
    int level = 0;
    int order = 0;
};

struct FlowEdge {
    int from = -1;
    int to = -1;
    QString label;
    bool dashed = false;
    bool arrow = true;
};

struct TreeItem {
    QString label;
    int depth = 0;
    int parent = -1;
    QVector<int> children;
    qreal x = 0;
    qreal y = 0;
};

QString cleanLabel(QString value)
{
    value = value.trimmed();
    if (value.size() >= 2
        && ((value.startsWith(QLatin1Char('"'))
             && value.endsWith(QLatin1Char('"')))
            || (value.startsWith(QLatin1Char('\''))
                && value.endsWith(QLatin1Char('\''))))) {
        value = value.mid(1, value.size() - 2);
    }
    value.replace(
        QRegularExpression(QStringLiteral("<br\\s*/?>"),
                           QRegularExpression::CaseInsensitiveOption),
        QStringLiteral("\n"));
    value.replace(QStringLiteral("&nbsp;"), QStringLiteral(" "));
    return value.trimmed();
}

ParsedNode parseFlowNode(QString token)
{
    token = token.trimmed();
    while (token.endsWith(QLatin1Char(';'))) {
        token.chop(1);
        token = token.trimmed();
    }
    static const QRegularExpression idPattern(
        QStringLiteral("^([A-Za-z_][A-Za-z0-9_.-]*)"));
    const auto id = idPattern.match(token);
    if (!id.hasMatch()) {
        return {};
    }

    ParsedNode node;
    node.id = id.captured(1);
    node.valid = true;
    const QString rest = token.mid(id.capturedLength()).trimmed();
    if (rest.isEmpty()) {
        node.label = node.id;
        node.shape = QStringLiteral("rect");
        return node;
    }

    auto wrapped = [&rest](const QString& open, const QString& close) {
        return rest.startsWith(open) && rest.endsWith(close)
            ? rest.mid(open.size(), rest.size() - open.size() - close.size())
            : QString();
    };
    QString label;
    if (rest.startsWith(QStringLiteral("(("))
        && rest.endsWith(QStringLiteral("))"))) {
        label = wrapped(QStringLiteral("(("), QStringLiteral("))"));
        node.shape = QStringLiteral("circle");
    } else if (rest.startsWith(QStringLiteral("(["))
               && rest.endsWith(QStringLiteral("])"))) {
        label = wrapped(QStringLiteral("(["), QStringLiteral("])"));
        node.shape = QStringLiteral("round");
    } else if (rest.startsWith(QStringLiteral("[["))
               && rest.endsWith(QStringLiteral("]]"))) {
        label = wrapped(QStringLiteral("[["), QStringLiteral("]]"));
        node.shape = QStringLiteral("rect");
    } else if (rest.startsWith(QStringLiteral("{{"))
               && rest.endsWith(QStringLiteral("}}"))) {
        label = wrapped(QStringLiteral("{{"), QStringLiteral("}}"));
        node.shape = QStringLiteral("hexagon");
    } else if (rest.startsWith(QLatin1Char('['))
               && rest.endsWith(QLatin1Char(']'))) {
        label = wrapped(QStringLiteral("["), QStringLiteral("]"));
        node.shape = QStringLiteral("rect");
    } else if (rest.startsWith(QLatin1Char('{'))
               && rest.endsWith(QLatin1Char('}'))) {
        label = wrapped(QStringLiteral("{"), QStringLiteral("}"));
        node.shape = QStringLiteral("decision");
    } else if (rest.startsWith(QLatin1Char('('))
               && rest.endsWith(QLatin1Char(')'))) {
        label = wrapped(QStringLiteral("("), QStringLiteral(")"));
        node.shape = QStringLiteral("round");
    } else {
        return {};
    }
    node.label = cleanLabel(label);
    if (node.label.isEmpty()) {
        node.label = node.id;
    }
    return node;
}

int ensureFlowNode(
    const ParsedNode& parsed,
    QVector<FlowNode>* nodes,
    QHash<QString, int>* nodeIndex)
{
    if (!parsed.valid) {
        return -1;
    }
    const auto known = nodeIndex->constFind(parsed.id);
    if (known != nodeIndex->cend()) {
        FlowNode& node = (*nodes)[known.value()];
        if (parsed.label != parsed.id) {
            node.label = parsed.label;
        }
        if (parsed.shape != QStringLiteral("rect")) {
            node.shape = parsed.shape;
        }
        return known.value();
    }
    const int index = nodes->size();
    nodes->append({
        parsed.id,
        parsed.label,
        parsed.shape,
        0,
        0
    });
    nodeIndex->insert(parsed.id, index);
    return index;
}

QVariantMap flowchartBlock(
    const QString& language,
    const QString& source)
{
    QVector<FlowNode> nodes;
    QVector<FlowEdge> edges;
    QHash<QString, int> nodeIndex;
    QString direction = QStringLiteral("TD");

    static const QRegularExpression header(
        QStringLiteral("^(?:flowchart|graph)\\s+(TD|TB|LR|RL|BT)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression arrowPattern(
        QStringLiteral(
            "\\s*(-{2,3}>?|-\\.+->|={2,}>)\\s*(?:\\|([^|]*)\\|\\s*)?"));
    static const QRegularExpression ignorable(
        QStringLiteral(
            "^(?:subgraph|end|style|classDef|class|click|linkStyle)\\b"),
        QRegularExpression::CaseInsensitiveOption);

    const QStringList rawLines =
        source.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    for (const QString& rawLine : rawLines) {
        QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const auto heading = header.match(line);
        if (heading.hasMatch()) {
            direction = heading.captured(1).toUpper();
            if (direction == QStringLiteral("TB")) {
                direction = QStringLiteral("TD");
            }
            continue;
        }
        if (ignorable.match(line).hasMatch()) {
            continue;
        }
        if (language == QStringLiteral("mermaid")
            && !line.contains(QRegularExpression(
                QStringLiteral("-->|---|-\\.+->|==>|->")))) {
            const ParsedNode parsed = parseFlowNode(line);
            ensureFlowNode(parsed, &nodes, &nodeIndex);
            continue;
        }

        const QStringList statements = line.split(
            QLatin1Char(';'), Qt::SkipEmptyParts);
        for (QString statement : statements) {
            statement = statement.trimmed();
            auto arrows = arrowPattern.globalMatch(statement);
            QVector<QRegularExpressionMatch> matches;
            while (arrows.hasNext()) {
                matches.append(arrows.next());
            }
            if (matches.isEmpty()) {
                ensureFlowNode(
                    parseFlowNode(statement), &nodes, &nodeIndex);
                continue;
            }

            int cursor = 0;
            int sourceNode = -1;
            QString pendingLabel;
            bool pendingDashed = false;
            bool pendingArrow = true;
            bool hasPending = false;
            for (const QRegularExpressionMatch& match : matches) {
                const QString token = statement.mid(
                    cursor, match.capturedStart() - cursor).trimmed();
                const int current = ensureFlowNode(
                    parseFlowNode(token), &nodes, &nodeIndex);
                if (current < 0) {
                    cursor = match.capturedEnd();
                    continue;
                }
                if (hasPending && sourceNode >= 0) {
                    edges.append({
                        sourceNode,
                        current,
                        cleanLabel(pendingLabel),
                        pendingDashed,
                        pendingArrow
                    });
                }
                sourceNode = current;
                const QString arrow = match.captured(1);
                pendingLabel = match.captured(2);
                pendingDashed = arrow.contains(QLatin1Char('.'));
                pendingArrow = arrow.contains(QLatin1Char('>'));
                hasPending = true;
                cursor = match.capturedEnd();
            }
            const QString tail = statement.mid(cursor).trimmed();
            const int target = ensureFlowNode(
                parseFlowNode(tail), &nodes, &nodeIndex);
            if (hasPending && target >= 0 && sourceNode >= 0) {
                edges.append({
                    sourceNode,
                    target,
                    cleanLabel(pendingLabel),
                    pendingDashed,
                    pendingArrow
                });
            }
        }
    }

    if (nodes.isEmpty()
        || (nodes.size() == 1 && edges.isEmpty()
            && language != QStringLiteral("flowchart")
            && language != QStringLiteral("flow"))) {
        return {};
    }

    QVector<QVector<int>> outgoing(nodes.size());
    QVector<int> indegree(nodes.size(), 0);
    for (int edgeIndex = 0; edgeIndex < edges.size(); ++edgeIndex) {
        const FlowEdge& edge = edges.at(edgeIndex);
        outgoing[edge.from].append(edgeIndex);
        ++indegree[edge.to];
    }
    QQueue<int> queue;
    for (int node = 0; node < nodes.size(); ++node) {
        if (indegree.at(node) == 0) {
            queue.enqueue(node);
        }
    }
    QVector<bool> processed(nodes.size(), false);
    while (!queue.isEmpty()) {
        const int node = queue.dequeue();
        processed[node] = true;
        for (const int edgeIndex : outgoing.at(node)) {
            const FlowEdge& edge = edges.at(edgeIndex);
            nodes[edge.to].level = qMax(
                nodes.at(edge.to).level, nodes.at(node).level + 1);
            if (--indegree[edge.to] == 0) {
                queue.enqueue(edge.to);
            }
        }
    }

    int maximumLevel = 0;
    for (const FlowNode& node : nodes) {
        maximumLevel = qMax(maximumLevel, node.level);
    }
    for (int node = 0; node < nodes.size(); ++node) {
        if (!processed.at(node)) {
            nodes[node].level = maximumLevel + 1;
        }
    }
    maximumLevel = 0;
    for (const FlowNode& node : nodes) {
        maximumLevel = qMax(maximumLevel, node.level);
    }
    if (direction == QStringLiteral("RL")
        || direction == QStringLiteral("BT")) {
        for (FlowNode& node : nodes) {
            node.level = maximumLevel - node.level;
        }
        direction = direction == QStringLiteral("RL")
            ? QStringLiteral("LR") : QStringLiteral("TD");
    }

    QHash<int, int> orders;
    QVariantList nativeNodes;
    for (const FlowNode& node : nodes) {
        QVariantMap native;
        native.insert(QStringLiteral("id"), node.id);
        native.insert(QStringLiteral("label"), node.label);
        native.insert(QStringLiteral("shape"), node.shape);
        native.insert(QStringLiteral("level"), node.level);
        native.insert(
            QStringLiteral("order"), orders[node.level]++);
        nativeNodes.append(native);
    }
    QVariantList nativeEdges;
    for (const FlowEdge& edge : edges) {
        QVariantMap native;
        native.insert(
            QStringLiteral("from"), nodes.at(edge.from).id);
        native.insert(
            QStringLiteral("to"), nodes.at(edge.to).id);
        native.insert(QStringLiteral("label"), edge.label);
        native.insert(QStringLiteral("dashed"), edge.dashed);
        native.insert(QStringLiteral("arrow"), edge.arrow);
        nativeEdges.append(native);
    }

    QVariantMap block;
    block.insert(QStringLiteral("type"), QStringLiteral("diagram"));
    block.insert(
        QStringLiteral("diagramType"), QStringLiteral("flowchart"));
    block.insert(QStringLiteral("direction"), direction);
    block.insert(QStringLiteral("nodes"), nativeNodes);
    block.insert(QStringLiteral("edges"), nativeEdges);
    return block;
}

QString mindmapLabel(QString value)
{
    value = value.trimmed();
    static const QRegularExpression heading(
        QStringLiteral("^#{1,6}\\s+(.*)$"));
    static const QRegularExpression list(
        QStringLiteral("^([-*+])\\s+(.*)$"));
    const auto headingMatch = heading.match(value);
    if (headingMatch.hasMatch()) {
        value = headingMatch.captured(1);
    } else {
        const auto listMatch = list.match(value);
        if (listMatch.hasMatch()) {
            value = listMatch.captured(2);
        }
    }

    static const QRegularExpression identifierPrefix(
        QStringLiteral("^[A-Za-z_][A-Za-z0-9_.-]*$"));
    const int doubleParen = value.indexOf(QStringLiteral("(("));
    const int doubleBrace = value.indexOf(QStringLiteral("{{"));
    const int square = value.indexOf(QLatin1Char('['));
    const int paren = value.indexOf(QLatin1Char('('));
    const int brace = value.indexOf(QLatin1Char('{'));
    int wrapper = -1;
    const QVector<int> candidates = {
        doubleParen, doubleBrace, square, paren, brace
    };
    for (const int candidate : candidates) {
        if (candidate > 0
            && (wrapper < 0 || candidate < wrapper)) {
            wrapper = candidate;
        }
    }
    if (wrapper > 0
        && identifierPrefix.match(value.left(wrapper).trimmed()).hasMatch()) {
        const QString wrapped = value.mid(wrapper);
        if (wrapped.startsWith(QStringLiteral("(("))
            && value.endsWith(QStringLiteral("))"))) {
            value = value.mid(
                wrapper + 2, value.size() - wrapper - 4);
        } else if (wrapped.startsWith(QStringLiteral("{{"))
                   && value.endsWith(QStringLiteral("}}"))) {
            value = value.mid(
                wrapper + 2, value.size() - wrapper - 4);
        } else if ((value.at(wrapper) == QLatin1Char('[')
                    && value.endsWith(QLatin1Char(']')))
                   || (value.at(wrapper) == QLatin1Char('(')
                       && value.endsWith(QLatin1Char(')')))
                   || (value.at(wrapper) == QLatin1Char('{')
                       && value.endsWith(QLatin1Char('}')))) {
            value = value.mid(
                wrapper + 1, value.size() - wrapper - 2);
        }
    }
    value.remove(QStringLiteral("**"));
    value.remove(QLatin1Char('`'));
    return cleanLabel(value);
}

QVariantMap mindmapBlock(
    const QString& language,
    const QString& source)
{
    QStringList lines =
        source.split(QRegularExpression(QStringLiteral("\\r?\\n")));
    bool shortSyntax = language == QStringLiteral("mermaid");
    int firstLine = 0;
    while (firstLine < lines.size()
           && lines.at(firstLine).trimmed().isEmpty()) {
        ++firstLine;
    }
    if (firstLine < lines.size()
        && lines.at(firstLine).trimmed().compare(
               QStringLiteral("mindmap"),
               Qt::CaseInsensitive) == 0) {
        shortSyntax = true;
        ++firstLine;
    }

    QVector<TreeItem> items;
    QVector<int> stack;
    int headingDepth = -1;
    static const QRegularExpression markdownHeading(
        QStringLiteral("^\\s{0,3}(#{1,6})\\s+(.*)$"));
    static const QRegularExpression markdownList(
        QStringLiteral("^(\\s*)[-*+]\\s+(.*)$"));
    for (int lineIndex = firstLine;
         lineIndex < lines.size(); ++lineIndex) {
        const QString line = lines.at(lineIndex);
        if (line.trimmed().isEmpty()) {
            continue;
        }

        QString label;
        int depth = 0;
        if (!shortSyntax) {
            const auto heading = markdownHeading.match(line);
            const auto bullet = markdownList.match(line);
            if (heading.hasMatch()) {
                headingDepth = heading.captured(1).size() - 1;
                depth = headingDepth;
                label = heading.captured(2);
            } else if (bullet.hasMatch()) {
                depth = headingDepth + 1
                    + bullet.captured(1).size() / 2;
                label = bullet.captured(2);
            } else {
                continue;
            }
        } else {
            int spaces = 0;
            while (spaces < line.size()
                   && line.at(spaces).isSpace()) {
                ++spaces;
            }
            depth = spaces / 2;
            label = line.trimmed();
        }
        label = mindmapLabel(label);
        if (label.isEmpty()) {
            continue;
        }

        if (items.isEmpty()) {
            depth = 0;
        }
        depth = qBound(0, depth, stack.size());
        int parent = -1;
        if (depth > 0 && depth <= stack.size()) {
            parent = stack.at(depth - 1);
        }
        if (stack.size() > depth) {
            stack.resize(depth);
        }
        const int itemIndex = items.size();
        items.append({label, depth, parent, {}, 0, 0});
        stack.append(itemIndex);
        if (parent >= 0) {
            items[parent].children.append(itemIndex);
        }
    }
    if (items.isEmpty()) {
        return {};
    }

    constexpr qreal nodeWidth = 176;
    constexpr qreal nodeHeight = 40;
    constexpr qreal horizontalGap = 54;
    constexpr qreal verticalGap = 16;
    constexpr qreal margin = 24;
    qreal nextLeafY = margin;
    qreal maximumX = 0;
    std::function<void(int)> position = [&](int itemIndex) {
        TreeItem& item = items[itemIndex];
        item.x = margin + item.depth * (nodeWidth + horizontalGap);
        maximumX = qMax(maximumX, item.x + nodeWidth);
        if (item.children.isEmpty()) {
            item.y = nextLeafY;
            nextLeafY += nodeHeight + verticalGap;
            return;
        }
        for (const int child : item.children) {
            position(child);
        }
        item.y = (items.at(item.children.first()).y
                  + items.at(item.children.last()).y) / 2;
    };
    for (int item = 0; item < items.size(); ++item) {
        if (items.at(item).parent < 0) {
            position(item);
        }
    }

    QVariantList nativeNodes;
    QVariantList nativeEdges;
    for (int itemIndex = 0; itemIndex < items.size(); ++itemIndex) {
        const TreeItem& item = items.at(itemIndex);
        QVariantMap native;
        native.insert(QStringLiteral("id"), QString::number(itemIndex));
        native.insert(QStringLiteral("label"), item.label);
        native.insert(QStringLiteral("shape"), QStringLiteral("round"));
        native.insert(QStringLiteral("level"), item.depth);
        native.insert(QStringLiteral("x"), item.x);
        native.insert(QStringLiteral("y"), item.y);
        native.insert(QStringLiteral("width"), nodeWidth);
        native.insert(QStringLiteral("height"), nodeHeight);
        nativeNodes.append(native);
        if (item.parent >= 0) {
            QVariantMap edge;
            edge.insert(
                QStringLiteral("from"),
                QString::number(item.parent));
            edge.insert(
                QStringLiteral("to"),
                QString::number(itemIndex));
            edge.insert(QStringLiteral("label"), QString());
            edge.insert(QStringLiteral("dashed"), false);
            edge.insert(QStringLiteral("arrow"), false);
            nativeEdges.append(edge);
        }
    }

    QVariantMap block;
    block.insert(QStringLiteral("type"), QStringLiteral("diagram"));
    block.insert(
        QStringLiteral("diagramType"), QStringLiteral("mindmap"));
    block.insert(QStringLiteral("direction"), QStringLiteral("LR"));
    block.insert(QStringLiteral("nodes"), nativeNodes);
    block.insert(QStringLiteral("edges"), nativeEdges);
    block.insert(
        QStringLiteral("canvasWidth"), maximumX + margin);
    block.insert(
        QStringLiteral("canvasHeight"),
        qMax(nodeHeight + margin * 2, nextLeafY - verticalGap + margin));
    return block;
}
}

QVariantMap QmlNativeDiagrams::parse(
    const QString& language,
    const QString& source)
{
    const QString normalized = language.trimmed().toLower();
    if (normalized == QStringLiteral("mindmap")) {
        return mindmapBlock(normalized, source);
    }
    if (normalized == QStringLiteral("mermaid")) {
        const QString trimmed = source.trimmed();
        if (trimmed.startsWith(
                QStringLiteral("mindmap"),
                Qt::CaseInsensitive)
            || QRegularExpression(
                   QStringLiteral("^\\s*(?:#{1,6}\\s+|[-*+]\\s+)"))
                   .match(trimmed).hasMatch()) {
            const QVariantMap mindmap =
                mindmapBlock(normalized, source);
            if (!mindmap.isEmpty()) {
                return mindmap;
            }
        }
        if (trimmed.startsWith(
                QStringLiteral("flowchart"), Qt::CaseInsensitive)
            || trimmed.startsWith(
                QStringLiteral("graph"), Qt::CaseInsensitive)
            || trimmed.contains(QStringLiteral("-->"))) {
            return flowchartBlock(normalized, source);
        }
        return {};
    }
    if (normalized == QStringLiteral("flowchart")
        || normalized == QStringLiteral("flow")) {
        return flowchartBlock(normalized, source);
    }
    return {};
}
