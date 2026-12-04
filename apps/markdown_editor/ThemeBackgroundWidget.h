#pragma once

#include <QPixmap>
#include <QWidget>

class QPainter;

class ThemeBackgroundWidget final : public QWidget
{
public:
    explicit ThemeBackgroundWidget(QWidget* parent = nullptr);

    void refreshFromTheme();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QPixmap m_background;
    QString m_fitMode = QStringLiteral("cover");
    int m_imageOpacity = 0;
    int m_imageBlur = 0;
};
