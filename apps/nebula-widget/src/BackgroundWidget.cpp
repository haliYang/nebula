#include "BackgroundWidget.h"

#include "nebula/theme/widget/DesignThemeManager.h"

#include <QFileInfo>
#include <QPainter>

BackgroundWidget::BackgroundWidget(QWidget* parent)
    : QWidget(parent)
{
    refreshFromTheme();
}

void BackgroundWidget::refreshFromTheme()
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    const QString imagePath = theme->backgroundImagePath();
    m_fitMode = theme->backgroundImageFit();
    m_imageOpacity = theme->backgroundImageOpacity();
    m_background = QPixmap(imagePath);
    if (!imagePath.isEmpty() && m_background.isNull()) {
        qWarning("Nebula: cannot load theme background image %s",
                 qPrintable(QFileInfo(imagePath).absoluteFilePath()));
    }
    update();
}

QColor BackgroundWidget::backgroundColor() const
{
    return DesignThemeManager::instance()->color(
        QStringLiteral("appBackground"), QColor(QStringLiteral("#0F1217")));
}

void BackgroundWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.fillRect(rect(), backgroundColor());
    if (m_background.isNull() || m_imageOpacity <= 0) {
        return;
    }

    painter.setOpacity(qBound(0, m_imageOpacity, 100) / 100.0);
    if (m_fitMode == QStringLiteral("contain")) {
        paintContain(painter, m_background);
    } else if (m_fitMode == QStringLiteral("tile")) {
        paintTile(painter, m_background);
    } else {
        paintCover(painter, m_background);
    }
}

void BackgroundWidget::paintCover(
    QPainter& painter, const QPixmap& pixmap)
{
    const QSize target = size();
    if (target.isEmpty() || pixmap.isNull()) {
        return;
    }
    const QPixmap scaled = pixmap.scaled(
        target, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const int x = (scaled.width() - target.width()) / 2;
    const int y = (scaled.height() - target.height()) / 2;
    painter.drawPixmap(rect(), scaled, QRect(QPoint(x, y), target));
}

void BackgroundWidget::paintContain(
    QPainter& painter, const QPixmap& pixmap)
{
    const QPixmap scaled = pixmap.scaled(
        size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const QPoint origin(
        (width() - scaled.width()) / 2,
        (height() - scaled.height()) / 2);
    painter.drawPixmap(origin, scaled);
}

void BackgroundWidget::paintTile(
    QPainter& painter, const QPixmap& pixmap)
{
    if (pixmap.isNull()) {
        return;
    }
    painter.drawTiledPixmap(rect(), pixmap);
}


