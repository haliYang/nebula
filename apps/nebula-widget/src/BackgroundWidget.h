#pragma once

#include <QColor>
#include <QPixmap>
#include <QWidget>

class QPainter;

/**
 * @brief 应用最底层背景容器。
 *
 * 纯色主题只绘制 appBackground；自定义主题设置图片后，会在同一层绘制
 * 整窗背景图。上层侧栏、标题栏和消息区由主题管理器追加半透明 QSS，
 * 因此图片可以贯穿整个窗口，而消息卡仍保持可读的实体表面。
 */
class BackgroundWidget : public QWidget
{
    Q_OBJECT

public:
    explicit BackgroundWidget(QWidget* parent = nullptr);
    /// 从当前主题重新读取背景颜色、图片路径、缩放方式和透明度。
    void refreshFromTheme();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QColor backgroundColor() const;
    void paintCover(QPainter& painter, const QPixmap& pixmap);
    void paintContain(QPainter& painter, const QPixmap& pixmap);
    void paintTile(QPainter& painter, const QPixmap& pixmap);

    QPixmap m_background;
    QString m_fitMode = QStringLiteral("cover");
    int m_imageOpacity = 80;
};

