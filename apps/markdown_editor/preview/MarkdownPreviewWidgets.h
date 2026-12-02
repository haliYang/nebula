#pragma once

#include <QTextBrowser>

class MarkdownPreviewBrowser final : public QTextBrowser
{
public:
    explicit MarkdownPreviewBrowser(QWidget* parent = nullptr);

    void setContentLayout(
        int maximumWidth,
        int horizontalPadding,
        int topPadding);

protected:
    QVariant loadResource(int type, const QUrl& name) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void updateContentMargins();

    int m_maximumContentWidth = 960;
    int m_horizontalPadding = 48;
    int m_topPadding = 28;
};
