#include "HeadingTreeWidget.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QAbstractItemModel>
#include <QPainter>
#include <QPen>
#include <QPolygonF>

HeadingTreeWidget::HeadingTreeWidget(QWidget* parent)
    : QTreeWidget(parent)
{
    setRootIsDecorated(true);
    setItemsExpandable(true);
    setIndentation(16);
}

void HeadingTreeWidget::drawBranches(
    QPainter* painter,
    const QRect& rect,
    const QModelIndex& index) const
{
    if (!painter || !index.isValid() || index.column() != 0) {
        return;
    }
    const bool themedNotebook =
        objectName() == QStringLiteral("NotebookTree");
    if (!themedNotebook) {
        QTreeWidget::drawBranches(painter, rect, index);
    }

    const bool hasChildren = index.model()->hasChildren(index);
    if (themedNotebook && hasChildren) {
        const int centerX =
            visualRect(index).left() - indentation() / 2;
        const int centerY = rect.center().y();
        QColor indicatorColor =
            DesignThemeManager::instance()->color(
                currentIndex() == index
                    ? QStringLiteral("appText")
                    : QStringLiteral("appTextMuted"),
                QColor(QStringLiteral("#9AA7B8")));
        indicatorColor.setAlpha(isEnabled() ? 235 : 120);

        QPolygonF triangle;
        if (isExpanded(index)) {
            triangle << QPointF(centerX - 3.5, centerY - 1.5)
                     << QPointF(centerX + 3.5, centerY - 1.5)
                     << QPointF(centerX, centerY + 2.5);
        } else {
            triangle << QPointF(centerX - 1.5, centerY - 3.5)
                     << QPointF(centerX + 2.5, centerY)
                     << QPointF(centerX - 1.5, centerY + 3.5);
        }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(indicatorColor);
        painter->drawPolygon(triangle);
        painter->restore();
    }

    if (!index.parent().isValid()) {
        return;
    }

    int depth = 0;
    for (QModelIndex parent = index.parent();
         parent.isValid(); parent = parent.parent()) {
        ++depth;
    }

    QVector<bool> continues(depth);
    QVector<bool> branches(depth);
    QModelIndex cursor = index;
    for (int level = depth - 1; level >= 0; --level) {
        const QModelIndex parent = cursor.parent();
        branches[level] = parent.model()->rowCount(parent) > 1;
        continues[level] =
            cursor.row() + 1 < parent.model()->rowCount(parent);
        cursor = parent;
    }

    QColor guideColor = DesignThemeManager::instance()->color(
        QStringLiteral("appBorderStrong"),
        QColor(QStringLiteral("#66788E")));
    guideColor.setAlpha(isEnabled() ? 220 : 110);

    QPen guidePen(guideColor, 1, Qt::CustomDashLine);
    guidePen.setDashPattern({1.0, 1.25});
    guidePen.setCapStyle(Qt::RoundCap);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(guidePen);

    const int itemIndent = indentation();
    const int textLeft = visualRect(index).left();
    const int centerY = rect.center().y();
    for (int level = 0; level < depth; ++level) {
        if (!branches.at(level)) {
            continue;
        }
        const int x =
            textLeft - (depth - level) * itemIndent;
        const int bottom = continues.at(level)
            ? rect.bottom() : centerY;
        painter->drawLine(x, rect.top(), x, bottom);
    }

    const int parentX = textLeft - itemIndent;
    const int elbowEnd = hasChildren
        ? textLeft - itemIndent / 2 : textLeft - 4;
    painter->drawLine(parentX, centerY, elbowEnd, centerY);
    painter->restore();
}
