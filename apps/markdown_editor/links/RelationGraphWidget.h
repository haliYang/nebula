#pragma once

#include "MarkdownRelations.h"

#include <QPoint>
#include <QPointF>
#include <QRectF>
#include <QSet>
#include <QVector>
#include <QWidget>

class QContextMenuEvent;
class QMouseEvent;
class QPainter;
class QPaintEvent;
class QResizeEvent;
class QTimer;
class QWheelEvent;

class RelationGraphWidget final : public QWidget
{
    Q_OBJECT

public:
    enum class Direction {
        Backlinks,
        Outlinks
    };

    explicit RelationGraphWidget(QWidget* parent = nullptr);

    void setDirection(Direction direction);
    void setData(
        const QString& currentTitle,
        const QVector<MarkdownRelationEntry>& entries);
    qreal zoomFactor() const;
    bool isMinimapVisible() const;
    QRectF minimapRect() const;
    QRectF viewportWorldRect() const;
    void setAllGroupsExpanded(bool expanded);

signals:
    void noteActivated(const QString& path);
    void noteContextRequested(
        const QString& path, const QPoint& globalPosition);
    void backgroundContextRequested(
        const QPoint& globalPosition);
    void groupExpansionChanged(
        const QString& groupKey, bool expanded);
    void zoomChanged(qreal zoom);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct LayoutChild {
        QRectF rect;
        int referenceIndex = -1;
    };

    struct LayoutGroup {
        QRectF frame;
        QRectF header;
        QRectF toggle;
        QVector<LayoutChild> children;
        const MarkdownRelationEntry* entry = nullptr;
    };

    void updateWorldMetrics();
    void clampPan();
    void setZoomAt(qreal zoom, const QPointF& anchor);
    void updateCursor(const QPointF& position);
    void updatePanFromMinimap(const QPointF& position);
    QRectF minimapContentRect() const;
    QRectF worldToMinimap(const QRectF& rect) const;
    void drawMinimap(QPainter& painter) const;
    QVector<LayoutGroup> layoutGroups() const;
    bool groupExpanded(
        const MarkdownRelationEntry& entry) const;
    void toggleGroup(const MarkdownRelationEntry& entry);
    void selectOccurrence(
        const MarkdownRelationEntry& entry,
        int referenceIndex);
    QString groupKey(
        const MarkdownRelationEntry& entry) const;

    Direction m_direction = Direction::Outlinks;
    QString m_currentTitle;
    QVector<MarkdownRelationEntry> m_entries;
    QTimer* m_animationTimer = nullptr;
    QSet<QString> m_collapsedGroups;
    QString m_selectedGroupKey;
    int m_selectedReferenceIndex = -1;
    qreal m_zoom = 1.0;
    qreal m_worldHeight = 0.0;
    QPointF m_pan;
    QPointF m_lastPointer;
    bool m_canvasPanning = false;
    bool m_minimapPanning = false;
    bool m_viewInitialized = false;
    int m_phase = 0;
};
