#include "RelationGraphWidget.h"

#include <QContextMenuEvent>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QResizeEvent>
#include <QTimer>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace {
constexpr qreal kGroupHeaderHeight = 62.0;
constexpr qreal kGroupHeaderFrameHeight = 64.0;
constexpr qreal kChildHeight = 46.0;
constexpr qreal kChildGap = 6.0;
constexpr qreal kGroupGap = 18.0;
constexpr qreal kGroupChildTopGap = 7.0;
constexpr qreal kGroupBottomPadding = 10.0;

QColor withAlpha(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return color;
}

QPointF cubicPoint(
    const QPainterPath& path, qreal ratio)
{
    return path.pointAtPercent(
        qBound<qreal>(0.0, ratio, 1.0));
}

void drawArrow(
    QPainter* painter,
    const QPointF& tip,
    const QPointF& previous,
    const QColor& color)
{
    const QLineF line(previous, tip);
    if (line.length() < 1.0) {
        return;
    }
    const qreal angle =
        std::atan2(line.dy(), line.dx());
    constexpr qreal kArrowLength = 9.0;
    constexpr qreal kSpread = 0.52;
    QPolygonF arrow;
    arrow.append(tip);
    arrow.append(tip - QPointF(
        std::cos(angle - kSpread) * kArrowLength,
        std::sin(angle - kSpread) * kArrowLength));
    arrow.append(tip - QPointF(
        std::cos(angle + kSpread) * kArrowLength,
        std::sin(angle + kSpread) * kArrowLength));
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawPolygon(arrow);
}

int occurrenceCount(const MarkdownRelationEntry& entry)
{
    return qMax(1, entry.references.size());
}

const MarkdownRelationReference* referenceAt(
    const MarkdownRelationEntry& entry, int index)
{
    if (index < 0 || index >= entry.references.size()) {
        return nullptr;
    }
    return &entry.references.at(index);
}

QString entryGroupKey(const MarkdownRelationEntry& entry)
{
    if (!entry.notePath.isEmpty()) {
        return entry.notePath;
    }
    return entry.title + QChar(0x1f) + entry.label;
}

QString entryTargetPath(const MarkdownRelationEntry& entry)
{
    return entry.resolved ? entry.notePath : QString();
}

QString occurrenceLabel(
    const MarkdownRelationEntry& entry, int index)
{
    const MarkdownRelationReference* reference =
        referenceAt(entry, index);
    if (reference) {
        return reference->label;
    }
    return entry.label.isEmpty() ? entry.title : entry.label;
}

int occurrenceLine(
    const MarkdownRelationEntry& entry, int index)
{
    const MarkdownRelationReference* reference =
        referenceAt(entry, index);
    return reference ? reference->line : entry.line;
}

QString occurrenceFragment(
    const MarkdownRelationEntry& entry, int index)
{
    const MarkdownRelationReference* reference =
        referenceAt(entry, index);
    return reference ? reference->fragment : entry.fragment;
}

bool occurrenceResolved(
    const MarkdownRelationEntry& entry, int index)
{
    const MarkdownRelationReference* reference =
        referenceAt(entry, index);
    return reference ? reference->resolved : entry.resolved;
}
}

RelationGraphWidget::RelationGraphWidget(QWidget* parent)
    : QWidget(parent)
    , m_animationTimer(new QTimer(this))
{
    setObjectName(QStringLiteral("RelationTopologyView"));
    setMinimumWidth(340);
    setSizePolicy(
        QSizePolicy::Expanding, QSizePolicy::Expanding);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(tr("关系拓扑图"));
    setToolTip(
        tr("滚轮缩放；拖动空白区域或左上角缩略图移动视角"));
    setAccessibleDescription(
        tr("关联笔记按分组显示。滚轮缩放，拖动画布或缩略图移动视角，"
           "双击节点打开文件"));
    m_animationTimer->setInterval(33);
    connect(m_animationTimer, &QTimer::timeout, this, [this] {
        m_phase = (m_phase + 1) % 120;
        update();
    });
    m_animationTimer->start();
}

void RelationGraphWidget::setDirection(Direction direction)
{
    if (m_direction == direction) {
        return;
    }
    m_direction = direction;
    update();
}

void RelationGraphWidget::setData(
    const QString& currentTitle,
    const QVector<MarkdownRelationEntry>& entries)
{
    const bool changedDocument =
        currentTitle != m_currentTitle;
    m_currentTitle = currentTitle;
    m_entries = entries;
    if (changedDocument) {
        m_zoom = 1.0;
        m_pan = QPointF();
        m_viewInitialized = false;
        emit zoomChanged(m_zoom);
    }

    QSet<QString> validGroups;
    for (const MarkdownRelationEntry& entry : m_entries) {
        validGroups.insert(groupKey(entry));
    }
    if (!m_selectedGroupKey.isEmpty()
        && !validGroups.contains(m_selectedGroupKey)) {
        m_selectedGroupKey.clear();
        m_selectedReferenceIndex = -1;
    }

    updateWorldMetrics();
    update();
}

bool RelationGraphWidget::groupExpanded(
    const MarkdownRelationEntry& entry) const
{
    return !m_collapsedGroups.contains(groupKey(entry));
}

void RelationGraphWidget::toggleGroup(
    const MarkdownRelationEntry& entry)
{
    const QString key = groupKey(entry);
    bool expanded = false;
    if (m_collapsedGroups.contains(key)) {
        m_collapsedGroups.remove(key);
        expanded = true;
    } else {
        m_collapsedGroups.insert(key);
    }
    emit groupExpansionChanged(key, expanded);
    updateWorldMetrics();
    update();
}

void RelationGraphWidget::selectOccurrence(
    const MarkdownRelationEntry& entry,
    int referenceIndex)
{
    m_selectedGroupKey = groupKey(entry);
    m_selectedReferenceIndex = referenceIndex;
    update();
}

QString RelationGraphWidget::groupKey(
    const MarkdownRelationEntry& entry) const
{
    return entryGroupKey(entry);
}

qreal RelationGraphWidget::zoomFactor() const
{
    return m_zoom;
}

bool RelationGraphWidget::isMinimapVisible() const
{
    constexpr qreal kEpsilon = 0.5;
    return width() * m_zoom > width() + kEpsilon
        || m_worldHeight * m_zoom > height() + kEpsilon;
}

QRectF RelationGraphWidget::minimapRect() const
{
    const qreal minimapWidth =
        qMin<qreal>(144.0, qMax<qreal>(96.0, width() * 0.30));
    const qreal minimapHeight =
        qMin<qreal>(96.0, qMax<qreal>(68.0, minimapWidth * 0.68));
    return QRectF(
        12.0,
        12.0, minimapWidth, minimapHeight);
}

QRectF RelationGraphWidget::viewportWorldRect() const
{
    const qreal zoom = qMax<qreal>(0.01, m_zoom);
    return QRectF(
        -m_pan.x() / zoom,
        -m_pan.y() / zoom,
        width() / zoom,
        height() / zoom);
}

void RelationGraphWidget::setAllGroupsExpanded(bool expanded)
{
    for (const MarkdownRelationEntry& entry : m_entries) {
        const QString key = groupKey(entry);
        bool changed = false;
        if (expanded) {
            changed = m_collapsedGroups.remove(key);
        } else if (!m_collapsedGroups.contains(key)) {
            m_collapsedGroups.insert(key);
            changed = true;
        }
        if (!changed) {
            continue;
        }
        emit groupExpansionChanged(key, expanded);
    }
    updateWorldMetrics();
    update();
}

void RelationGraphWidget::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHints(
        QPainter::Antialiasing
        | QPainter::TextAntialiasing);

    const QColor accent =
        palette().color(QPalette::Highlight);
    const QColor border =
        palette().color(QPalette::Mid);
    const QColor card =
        palette().color(QPalette::Base).lightnessF() < 0.5
        ? palette().color(QPalette::Base).lighter(128)
        : palette().color(QPalette::Base).darker(104);
    const QColor childCard =
        card.lightnessF() < 0.5
        ? card.lighter(112) : card.darker(102);
    QColor text = palette().color(QPalette::Text);
    if (qAbs(text.lightnessF() - card.lightnessF()) < 0.35) {
        text = card.lightnessF() < 0.5
            ? QColor(Qt::white) : QColor(Qt::black);
    }
    const QColor muted = withAlpha(text, 145);
    const QColor nodeBorder = withAlpha(border, 190);
    const QColor headerFill = withAlpha(accent, 20);

    painter.save();
    painter.translate(m_pan);
    painter.scale(m_zoom, m_zoom);

    const qreal edgeInset =
        qMax<qreal>(90.0, width() * 0.25);
    const qreal centerX =
        m_direction == Direction::Outlinks
        ? edgeInset : width() - edgeInset;
    const qreal hubWidth =
        qMin<qreal>(168.0, width() * 0.34);
    const qreal centerY = m_worldHeight / 2.0;
    const QRectF centerRect(
        centerX - hubWidth / 2.0,
        centerY - 32, hubWidth, 64);

    const QVector<LayoutGroup> groups = layoutGroups();
    const qreal animationRatio =
        static_cast<qreal>(m_phase) / 120.0;

    for (int index = 0; index < groups.size(); ++index) {
        const LayoutGroup& group = groups.at(index);
        if (!group.entry) {
            continue;
        }
        const QPointF source =
            m_direction == Direction::Outlinks
            ? QPointF(centerRect.right(), centerY)
            : QPointF(
                  group.header.right(),
                  group.header.center().y());
        const QPointF target =
            m_direction == Direction::Outlinks
            ? QPointF(
                  group.header.left(),
                  group.header.center().y())
            : QPointF(centerRect.left(), centerY);
        const qreal curve =
            qMax<qreal>(
                40.0,
                qAbs(target.x() - source.x()) * 0.45);
        QPainterPath path(source);
        path.cubicTo(
            source + QPointF(curve, 0),
            target - QPointF(curve, 0),
            target);

        QColor edgeColor =
            group.entry->resolved
            ? withAlpha(accent, 185)
            : withAlpha(muted, 155);
        QPen edgePen(
            edgeColor,
            group.entry->resolved ? 1.8 : 1.3,
            group.entry->resolved
                ? Qt::SolidLine : Qt::DashLine);
        if (group.entry->resolved) {
            edgePen.setDashPattern({6.0, 4.0});
            edgePen.setDashOffset(
                -animationRatio * 24.0);
        }
        painter.setPen(edgePen);
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);

        const qreal moving =
            std::fmod(
                animationRatio
                    + static_cast<qreal>(index) * 0.17,
                1.0);
        const QPointF dot =
            cubicPoint(path, moving);
        QColor glow = edgeColor;
        glow.setAlpha(55);
        painter.setPen(Qt::NoPen);
        painter.setBrush(glow);
        painter.drawEllipse(dot, 7.0, 7.0);
        painter.setBrush(edgeColor);
        painter.drawEllipse(dot, 2.8, 2.8);
        drawArrow(
            &painter,
            target,
            cubicPoint(path, 0.965),
            edgeColor);
    }

    painter.setPen(QPen(accent, 2.0));
    painter.setBrush(withAlpha(accent, 42));
    painter.drawRoundedRect(centerRect, 10, 10);
    QFont centerFont = painter.font();
    centerFont.setBold(true);
    centerFont.setPointSizeF(10.0);
    painter.setFont(centerFont);
    painter.setPen(text);
    painter.drawText(
        centerRect.adjusted(12, 8, -12, -8),
        Qt::AlignCenter | Qt::TextWordWrap,
        m_currentTitle.isEmpty()
            ? tr("当前文档")
            : m_currentTitle);

    for (const LayoutGroup& group : groups) {
        if (!group.entry || group.children.isEmpty()) {
            continue;
        }
        const qreal spineX = group.frame.left() + 10.0;
        const qreal spineTop = group.header.bottom();
        const qreal spineBottom =
            group.children.constLast().rect.center().y();
        painter.setPen(QPen(
            withAlpha(accent, 125), 1.4));
        painter.drawLine(
            QPointF(spineX, spineTop),
            QPointF(spineX, spineBottom));
        for (const LayoutChild& child : group.children) {
            painter.drawLine(
                QPointF(spineX, child.rect.center().y()),
                QPointF(child.rect.left(), child.rect.center().y()));
        }
    }

    for (const LayoutGroup& group : groups) {
        if (!group.entry) {
            continue;
        }
        const QString key = groupKey(*group.entry);
        const bool groupSelected =
            m_selectedGroupKey == key;
        const bool expanded = groupExpanded(*group.entry);
        const int count = occurrenceCount(*group.entry);

        painter.setPen(QPen(
            groupSelected ? accent : nodeBorder,
            groupSelected ? 2.2 : 1.2,
            group.entry->resolved
                ? Qt::SolidLine : Qt::DashLine));
        painter.setBrush(card);
        painter.drawRoundedRect(group.frame, 11, 11);

        QPainterPath headerPath;
        headerPath.addRoundedRect(
            group.header, 9, 9);
        painter.fillPath(headerPath, headerFill);

        painter.setPen(QPen(
            withAlpha(accent, groupSelected ? 220 : 125),
            1.0));
        painter.drawLine(
            QPointF(
                group.header.left() + 7,
                group.header.bottom()),
            QPointF(
                group.header.right() - 7,
                group.header.bottom()));

        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(
            QRectF(
                group.header.left() + 9,
                group.header.top() + 11,
                3,
                group.header.height() - 22),
            1.5, 1.5);

        const QString countText =
            QStringLiteral("×%1").arg(count);
        QFont countFont = painter.font();
        countFont.setBold(true);
        countFont.setPointSizeF(7.8);
        painter.setFont(countFont);
        const QFontMetrics countMetrics(countFont);
        const qreal countWidth =
            countMetrics.horizontalAdvance(countText) + 10.0;
        const QRectF countRect(
            group.toggle.left() - countWidth - 6,
            group.header.center().y() - 10,
            countWidth, 20);
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(accent, 34));
        painter.drawRoundedRect(countRect, 9, 9);
        painter.setPen(
            group.entry->resolved ? accent : muted);
        painter.drawText(
            countRect, Qt::AlignCenter, countText);

        QFont titleFont = painter.font();
        titleFont.setBold(true);
        titleFont.setPointSizeF(9.2);
        painter.setFont(titleFont);
        const QRectF titleRect(
            group.header.left() + 18,
            group.header.top() + 7,
            qMax<qreal>(
                20.0,
                countRect.left() - group.header.left()
                    - 25),
            21);
        painter.setPen(text);
        painter.drawText(
            titleRect,
            Qt::AlignLeft | Qt::AlignVCenter,
            painter.fontMetrics().elidedText(
                group.entry->title.isEmpty()
                    ? occurrenceLabel(*group.entry, 0)
                    : group.entry->title,
                Qt::ElideRight,
                static_cast<int>(titleRect.width())));

        QFont detailFont = painter.font();
        detailFont.setBold(false);
        detailFont.setPointSizeF(7.8);
        painter.setFont(detailFont);
        const QString detail =
            group.entry->resolved
            ? QFileInfo(
                  group.entry->notePath).fileName()
            : tr("未解析目标");
        const QRectF detailRect(
            titleRect.left(),
            group.header.top() + 30,
            titleRect.width(),
            19);
        painter.setPen(muted);
        painter.drawText(
            detailRect,
            Qt::AlignLeft | Qt::AlignVCenter,
            painter.fontMetrics().elidedText(
                detail,
                Qt::ElideMiddle,
                static_cast<int>(detailRect.width())));

        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(accent, 28));
        painter.drawEllipse(group.toggle);
        QPainterPath chevron;
        const QPointF toggleCenter =
            group.toggle.center();
        if (expanded) {
            chevron.moveTo(
                toggleCenter + QPointF(-4.0, -2.0));
            chevron.lineTo(
                toggleCenter + QPointF(0.0, 2.5));
            chevron.lineTo(
                toggleCenter + QPointF(4.0, -2.0));
        } else {
            chevron.moveTo(
                toggleCenter + QPointF(-2.0, -4.0));
            chevron.lineTo(
                toggleCenter + QPointF(2.5, 0.0));
            chevron.lineTo(
                toggleCenter + QPointF(-2.0, 4.0));
        }
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(
            text, 1.5, Qt::SolidLine,
            Qt::RoundCap, Qt::RoundJoin));
        painter.drawPath(chevron);

        if (!expanded) {
            continue;
        }

        for (const LayoutChild& child : group.children) {
            const bool childSelected =
                groupSelected
                && m_selectedReferenceIndex
                    == child.referenceIndex;
            const bool resolved =
                occurrenceResolved(
                    *group.entry,
                    child.referenceIndex);
            painter.setPen(QPen(
                childSelected ? accent : nodeBorder,
                childSelected ? 1.8 : 1.0,
                resolved ? Qt::SolidLine : Qt::DashLine));
            painter.setBrush(childCard);
            painter.drawRoundedRect(child.rect, 7, 7);

            QFont childFont = painter.font();
            childFont.setBold(false);
            childFont.setPointSizeF(8.3);
            painter.setFont(childFont);
            const QString label =
                occurrenceLabel(
                    *group.entry,
                    child.referenceIndex);
            const int line =
                occurrenceLine(
                    *group.entry,
                    child.referenceIndex);
            const QString firstLine =
                line > 0
                ? tr("第 %1 行 · %2").arg(line).arg(label)
                : label;
            QString secondLine =
                occurrenceFragment(
                    *group.entry,
                    child.referenceIndex);
            if (!secondLine.isEmpty()) {
                secondLine.prepend(QLatin1Char('#'));
            }
            if (!resolved) {
                secondLine = secondLine.isEmpty()
                    ? tr("未解析")
                    : secondLine + tr(" · 未解析");
            }
            const QRectF childTextRect =
                child.rect.adjusted(10, 4, -10, -4);
            painter.setPen(resolved ? text : muted);
            painter.drawText(
                QRectF(
                    childTextRect.left(),
                    childTextRect.top(),
                    childTextRect.width(),
                    secondLine.isEmpty() ? 38 : 18),
                Qt::AlignLeft | Qt::AlignVCenter,
                painter.fontMetrics().elidedText(
                    firstLine,
                    Qt::ElideRight,
                    static_cast<int>(childTextRect.width())));
            if (!secondLine.isEmpty()) {
                painter.setPen(muted);
                painter.drawText(
                    QRectF(
                        childTextRect.left(),
                        childTextRect.top() + 20,
                        childTextRect.width(),
                        18),
                    Qt::AlignLeft | Qt::AlignVCenter,
                    painter.fontMetrics().elidedText(
                        secondLine,
                        Qt::ElideMiddle,
                        static_cast<int>(childTextRect.width())));
            }
        }
    }

    if (groups.isEmpty()) {
        painter.setPen(muted);
        painter.drawText(
            QRectF(
                0, 0, width(), m_worldHeight
            ).adjusted(30, 30, -30, -30),
            Qt::AlignCenter | Qt::TextWordWrap,
            m_direction == Direction::Backlinks
                ? tr("还没有其他文档链接到当前文档")
                : tr("当前文档还没有解析到出链"));
    }
    painter.restore();

    QFont zoomFont = painter.font();
    zoomFont.setBold(true);
    zoomFont.setPointSizeF(7.5);
    painter.setFont(zoomFont);
    const QString zoomText =
        QStringLiteral("%1%")
            .arg(qRound(m_zoom * 100.0));
    const QFontMetrics zoomMetrics(zoomFont);
    const QRectF zoomBadge(
        10.0,
        height() - 28.0,
        zoomMetrics.horizontalAdvance(zoomText) + 16.0,
        20.0);
    painter.setPen(QPen(withAlpha(border, 140), 1.0));
    painter.setBrush(withAlpha(card, 220));
    painter.drawRoundedRect(zoomBadge, 8, 8);
    painter.setPen(muted);
    painter.drawText(zoomBadge, Qt::AlignCenter, zoomText);

    if (isMinimapVisible()) {
        drawMinimap(painter);
    }
}

void RelationGraphWidget::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    updateWorldMetrics();
}

void RelationGraphWidget::mousePressEvent(
    QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton
        && event->button() != Qt::MiddleButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    if (isMinimapVisible()
        && minimapRect().contains(event->pos())) {
        m_minimapPanning = true;
        m_lastPointer = event->pos();
        setCursor(Qt::ClosedHandCursor);
        updatePanFromMinimap(event->pos());
        event->accept();
        return;
    }
    if (event->button() == Qt::MiddleButton) {
        m_canvasPanning = true;
        m_lastPointer = event->pos();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }

    const QPointF worldPosition =
        (QPointF(event->pos()) - m_pan) / m_zoom;
    const QVector<LayoutGroup> groups = layoutGroups();
    for (const LayoutGroup& group : groups) {
        if (!group.entry) {
            continue;
        }
        if (group.toggle.contains(worldPosition)) {
            toggleGroup(*group.entry);
            event->accept();
            return;
        }
        if (group.header.contains(worldPosition)) {
            selectOccurrence(*group.entry, -1);
            event->accept();
            return;
        }
        for (const LayoutChild& child : group.children) {
            if (child.rect.contains(worldPosition)) {
                selectOccurrence(
                    *group.entry, child.referenceIndex);
                event->accept();
                return;
            }
        }
        if (group.frame.contains(worldPosition)) {
            selectOccurrence(*group.entry, -1);
            event->accept();
            return;
        }
    }
    m_canvasPanning = true;
    m_lastPointer = event->pos();
    setCursor(Qt::ClosedHandCursor);
    event->accept();
}

void RelationGraphWidget::mouseMoveEvent(QMouseEvent* event)
{
    if (m_minimapPanning) {
        updatePanFromMinimap(event->pos());
        event->accept();
        return;
    }
    if (m_canvasPanning) {
        const QPointF delta =
            QPointF(event->pos()) - m_lastPointer;
        m_lastPointer = event->pos();
        m_pan += delta;
        clampPan();
        update();
        event->accept();
        return;
    }
    updateCursor(event->pos());
    QWidget::mouseMoveEvent(event);
}

void RelationGraphWidget::mouseReleaseEvent(QMouseEvent* event)
{
    if (m_minimapPanning
        && event->button() == Qt::LeftButton) {
        m_minimapPanning = false;
        updateCursor(event->pos());
        event->accept();
        return;
    }
    if (m_canvasPanning
        && (event->button() == Qt::LeftButton
            || event->button() == Qt::MiddleButton)) {
        m_canvasPanning = false;
        updateCursor(event->pos());
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void RelationGraphWidget::mouseDoubleClickEvent(
    QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }
    if (isMinimapVisible()
        && minimapRect().contains(event->pos())) {
        event->accept();
        return;
    }
    const QPointF worldPosition =
        (QPointF(event->pos()) - m_pan) / m_zoom;
    const QVector<LayoutGroup> groups = layoutGroups();
    for (const LayoutGroup& group : groups) {
        if (!group.entry) {
            continue;
        }
        if (group.toggle.contains(worldPosition)) {
            event->accept();
            return;
        }
        bool opens = group.header.contains(worldPosition);
        int referenceIndex = -1;
        for (const LayoutChild& child : group.children) {
            if (child.rect.contains(worldPosition)) {
                opens = true;
                referenceIndex = child.referenceIndex;
                break;
            }
        }
        if (!opens) {
            continue;
        }
        selectOccurrence(*group.entry, referenceIndex);
        const QString path =
            entryTargetPath(*group.entry);
        if (!path.isEmpty()) {
            emit noteActivated(path);
        }
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void RelationGraphWidget::wheelEvent(QWheelEvent* event)
{
    int delta = event->angleDelta().y();
    if (delta == 0) {
        delta = event->pixelDelta().y();
    }
    if (delta == 0) {
        event->ignore();
        return;
    }
    const qreal steps = static_cast<qreal>(delta) / 120.0;
    setZoomAt(
        m_zoom * std::pow(1.15, steps),
        QPointF(event->pos()));
    event->accept();
}

void RelationGraphWidget::leaveEvent(QEvent* event)
{
    if (!m_canvasPanning && !m_minimapPanning) {
        unsetCursor();
    }
    QWidget::leaveEvent(event);
}

void RelationGraphWidget::contextMenuEvent(
    QContextMenuEvent* event)
{
    if (isMinimapVisible()
        && minimapRect().contains(event->pos())) {
        event->accept();
        return;
    }
    const QPointF worldPosition =
        (QPointF(event->pos()) - m_pan) / m_zoom;
    const QVector<LayoutGroup> groups = layoutGroups();
    for (const LayoutGroup& group : groups) {
        if (!group.entry
            || !group.frame.contains(worldPosition)) {
            continue;
        }
        int referenceIndex = -1;
        for (const LayoutChild& child : group.children) {
            if (child.rect.contains(worldPosition)) {
                referenceIndex = child.referenceIndex;
                break;
            }
        }
        selectOccurrence(*group.entry, referenceIndex);
        const QString path =
            entryTargetPath(*group.entry);
        if (!path.isEmpty()) {
            emit noteContextRequested(
                path, event->globalPos());
        }
        event->accept();
        return;
    }
    if (!m_entries.isEmpty()) {
        emit backgroundContextRequested(event->globalPos());
        event->accept();
        return;
    }
    QWidget::contextMenuEvent(event);
}

void RelationGraphWidget::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange
        || event->type() == QEvent::StyleChange) {
        update();
    }
}

void RelationGraphWidget::updateWorldMetrics()
{
    qreal contentHeight = 0;
    for (const MarkdownRelationEntry& entry : m_entries) {
        contentHeight += kGroupHeaderFrameHeight;
        if (groupExpanded(entry)) {
            const int count = occurrenceCount(entry);
            contentHeight +=
                kGroupChildTopGap
                + count * kChildHeight
                + qMax(0, count - 1) * kChildGap
                + kGroupBottomPadding;
        }
    }
    if (m_entries.size() > 1) {
        contentHeight +=
            (m_entries.size() - 1) * kGroupGap;
    }
    m_worldHeight = qMax<qreal>(
        height(), contentHeight + 96.0);
    if (!m_viewInitialized) {
        m_pan = QPointF();
        m_viewInitialized = true;
    }
    clampPan();
}

void RelationGraphWidget::clampPan()
{
    const qreal scaledWidth = width() * m_zoom;
    const qreal scaledHeight = m_worldHeight * m_zoom;
    constexpr qreal kEpsilon = 0.5;

    if (scaledWidth <= width() + kEpsilon) {
        m_pan.setX((width() - scaledWidth) / 2.0);
    } else {
        m_pan.setX(qBound(
            width() - scaledWidth, m_pan.x(), 0.0));
    }

    if (scaledHeight <= height() + kEpsilon) {
        m_pan.setY((height() - scaledHeight) / 2.0);
    } else {
        m_pan.setY(qBound(
            height() - scaledHeight, m_pan.y(), 0.0));
    }
}

void RelationGraphWidget::setZoomAt(
    qreal zoom, const QPointF& anchor)
{
    const qreal clampedZoom =
        qBound<qreal>(0.45, zoom, 2.6);
    if (qFuzzyCompare(clampedZoom, m_zoom)) {
        return;
    }
    const QPointF worldAnchor =
        (anchor - m_pan) / m_zoom;
    m_zoom = clampedZoom;
    m_pan = anchor - worldAnchor * m_zoom;
    clampPan();
    emit zoomChanged(m_zoom);
    update();
}

void RelationGraphWidget::updateCursor(
    const QPointF& position)
{
    if (isMinimapVisible()
        && minimapRect().contains(position)) {
        setCursor(Qt::PointingHandCursor);
        return;
    }
    unsetCursor();
}

void RelationGraphWidget::updatePanFromMinimap(
    const QPointF& position)
{
    const QRectF content = minimapContentRect();
    if (content.width() <= 0.0 || content.height() <= 0.0) {
        return;
    }
    const qreal ratioX = qBound<qreal>(
        0.0,
        (position.x() - content.left()) / content.width(),
        1.0);
    const qreal ratioY = qBound<qreal>(
        0.0,
        (position.y() - content.top()) / content.height(),
        1.0);
    const QPointF worldPoint(
        ratioX * width(), ratioY * m_worldHeight);
    m_pan = QPointF(
        width() / 2.0 - worldPoint.x() * m_zoom,
        height() / 2.0 - worldPoint.y() * m_zoom);
    clampPan();
    update();
}

QRectF RelationGraphWidget::minimapContentRect() const
{
    const QRectF frame = minimapRect();
    const QRectF inner = frame.adjusted(7, 7, -7, -7);
    const qreal worldWidth =
        qMax<qreal>(1.0, width());
    const qreal worldHeight =
        qMax<qreal>(1.0, m_worldHeight);
    const qreal scale = qMin(
        inner.width() / worldWidth,
        inner.height() / worldHeight);
    const QSizeF contentSize(
        worldWidth * scale, worldHeight * scale);
    return QRectF(
        inner.center().x() - contentSize.width() / 2.0,
        inner.center().y() - contentSize.height() / 2.0,
        contentSize.width(),
        contentSize.height());
}

QRectF RelationGraphWidget::worldToMinimap(
    const QRectF& source) const
{
    const QRectF content = minimapContentRect();
    const qreal worldWidth =
        qMax<qreal>(1.0, width());
    const qreal worldHeight =
        qMax<qreal>(1.0, m_worldHeight);
    return QRectF(
        content.left()
            + source.left() / worldWidth * content.width(),
        content.top()
            + source.top() / worldHeight * content.height(),
        source.width() / worldWidth * content.width(),
        source.height() / worldHeight * content.height());
}

QVector<RelationGraphWidget::LayoutGroup>
RelationGraphWidget::layoutGroups() const
{
    QVector<LayoutGroup> result;
    if (m_entries.isEmpty()) {
        return result;
    }

    const qreal groupWidth =
        qMin<qreal>(
            280.0,
            qMax<qreal>(170.0, width() * 0.48));
    const qreal edgeInset =
        qMax<qreal>(90.0, width() * 0.25);
    const qreal x =
        m_direction == Direction::Outlinks
        ? width() - edgeInset : edgeInset;

    qreal totalHeight = 0;
    for (const MarkdownRelationEntry& entry : m_entries) {
        totalHeight += kGroupHeaderFrameHeight;
        if (groupExpanded(entry)) {
            const int count = occurrenceCount(entry);
            totalHeight +=
                kGroupChildTopGap
                + count * kChildHeight
                + qMax(0, count - 1) * kChildGap
                + kGroupBottomPadding;
        }
    }
    if (m_entries.size() > 1) {
        totalHeight +=
            (m_entries.size() - 1) * kGroupGap;
    }

    qreal y = qMax(
        28.0, (m_worldHeight - totalHeight) / 2.0);
    result.reserve(m_entries.size());
    for (const MarkdownRelationEntry& entry : m_entries) {
        const bool expanded = groupExpanded(entry);
        const int count = occurrenceCount(entry);
        const qreal frameHeight =
            kGroupHeaderFrameHeight
            + (expanded
                   ? kGroupChildTopGap
                       + count * kChildHeight
                       + qMax(0, count - 1) * kChildGap
                       + kGroupBottomPadding
                   : 0);

        LayoutGroup group;
        group.entry = &entry;
        group.frame = QRectF(
            x - groupWidth / 2.0,
            y, groupWidth, frameHeight);
        group.header = QRectF(
            group.frame.left() + 1,
            group.frame.top() + 1,
            group.frame.width() - 2,
            kGroupHeaderHeight);
        group.toggle = QRectF(
            group.header.right() - 30,
            group.header.center().y() - 11,
            22, 22);

        if (expanded) {
            qreal childTop =
                group.header.bottom() + kGroupChildTopGap;
            for (int index = 0; index < count; ++index) {
                LayoutChild child;
                child.referenceIndex = index;
                child.rect = QRectF(
                    group.frame.left() + 18,
                    childTop,
                    group.frame.width() - 36,
                    kChildHeight);
                group.children.append(child);
                childTop += kChildHeight + kChildGap;
            }
        }

        result.append(group);
        y += frameHeight + kGroupGap;
    }
    return result;
}

void RelationGraphWidget::drawMinimap(
    QPainter& painter) const
{
    const QRectF frame = minimapRect();
    const QRectF content = minimapContentRect();
    if (content.isEmpty()) {
        return;
    }

    const QColor accent =
        palette().color(QPalette::Highlight);
    const QColor border =
        palette().color(QPalette::Mid);
    const QColor surface =
        palette().color(QPalette::Base);
    const QColor text =
        palette().color(QPalette::Text);

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(withAlpha(border, 205), 1.0));
    painter.setBrush(withAlpha(surface, 238));
    painter.drawRoundedRect(frame, 8, 8);

    QPainterPath clip;
    clip.addRoundedRect(frame.adjusted(1, 1, -1, -1), 7, 7);
    painter.setClipPath(clip);
    painter.setPen(QPen(withAlpha(border, 110), 1.0));
    painter.setBrush(withAlpha(
        surface.lightnessF() < 0.5
            ? surface.lighter(122) : surface.darker(103),
        210));
    painter.drawRect(content);

    const qreal edgeInset =
        qMax<qreal>(90.0, width() * 0.25);
    const qreal centerX =
        m_direction == Direction::Outlinks
        ? edgeInset : width() - edgeInset;
    const qreal hubWidth =
        qMin<qreal>(168.0, width() * 0.34);
    const QRectF hub(
        centerX - hubWidth / 2.0,
        m_worldHeight / 2.0 - 32,
        hubWidth, 64);
    const QRectF miniHub = worldToMinimap(hub);

    const QVector<LayoutGroup> groups = layoutGroups();
    for (const LayoutGroup& group : groups) {
        if (!group.entry) {
            continue;
        }
        const QRectF miniHeader =
            worldToMinimap(group.header);
        const QPointF source =
            m_direction == Direction::Outlinks
            ? QPointF(miniHub.right(), miniHub.center().y())
            : QPointF(miniHeader.right(), miniHeader.center().y());
        const QPointF target =
            m_direction == Direction::Outlinks
            ? QPointF(miniHeader.left(), miniHeader.center().y())
            : QPointF(miniHub.left(), miniHub.center().y());
        painter.setPen(QPen(
            group.entry->resolved
                ? withAlpha(accent, 125)
                : withAlpha(text, 60),
            0.8,
            group.entry->resolved
                ? Qt::SolidLine : Qt::DashLine));
        painter.drawLine(source, target);

        painter.setPen(QPen(
            groupKey(*group.entry) == m_selectedGroupKey
                ? accent
                : withAlpha(border, 135),
            groupKey(*group.entry) == m_selectedGroupKey
                ? 1.2 : 0.7));
        painter.setBrush(
            group.entry->resolved
                ? withAlpha(accent, 25)
                : withAlpha(text, 14));
        painter.drawRoundedRect(
            worldToMinimap(group.frame), 2, 2);
    }

    painter.setPen(QPen(withAlpha(accent, 210), 1.0));
    painter.setBrush(withAlpha(accent, 70));
    painter.drawRoundedRect(miniHub, 2, 2);

    const QRectF visibleWorld =
        viewportWorldRect().intersected(
            QRectF(0, 0, width(), m_worldHeight));
    if (!visibleWorld.isEmpty()) {
        const QRectF visibleMini =
            worldToMinimap(visibleWorld);
        painter.setPen(QPen(accent, 1.6));
        painter.setBrush(withAlpha(accent, 38));
        painter.drawRoundedRect(visibleMini, 3, 3);
    }

    painter.restore();
}
