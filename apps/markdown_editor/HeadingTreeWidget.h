#pragma once

#include <QTreeWidget>

class HeadingTreeWidget final : public QTreeWidget
{
public:
    explicit HeadingTreeWidget(QWidget* parent = nullptr);

protected:
    void drawBranches(QPainter* painter,
                      const QRect& rect,
                      const QModelIndex& index) const override;
};
