#pragma once

#include <QTreeWidget>

namespace MarkdownHeadingItem {
constexpr int LineRole = Qt::UserRole;
constexpr int IndexRole = Qt::UserRole + 1;
constexpr int LevelRole = Qt::UserRole + 2;
} // namespace MarkdownHeadingItem

class HeadingTreeWidget final : public QTreeWidget
{
public:
    explicit HeadingTreeWidget(QWidget* parent = nullptr);

protected:
    void drawBranches(QPainter* painter,
                      const QRect& rect,
                      const QModelIndex& index) const override;
};
