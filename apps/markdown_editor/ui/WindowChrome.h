#pragma once

#include <QToolBar>
#include <QWidget>

class MarkdownWindowTitleBar final : public QToolBar
{
public:
    using QToolBar::QToolBar;

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
};

class MarkdownWindowBorderOverlay final : public QWidget
{
public:
    explicit MarkdownWindowBorderOverlay(QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
};
