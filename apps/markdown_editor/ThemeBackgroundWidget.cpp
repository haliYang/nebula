#include "ThemeBackgroundWidget.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QFileInfo>
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QImage>
#include <QPainter>
#include <QtMath>

namespace {
QPixmap blurredBackground(
    const QPixmap& source, int radius)
{
    if (source.isNull() || radius <= 0) {
        return source;
    }
    const int margin = qCeil(radius * 2.0);
    const QSize canvasSize(
        source.width() + margin * 2,
        source.height() + margin * 2);
    QImage canvas(
        canvasSize, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    {
        QPainter painter(&canvas);
        painter.drawPixmap(margin, margin, source);
    }

    QGraphicsScene scene;
    scene.setSceneRect(
        0, 0, canvas.width(), canvas.height());
    QGraphicsPixmapItem* item =
        scene.addPixmap(QPixmap::fromImage(canvas));
    auto* effect = new QGraphicsBlurEffect;
    effect->setBlurRadius(radius);
    item->setGraphicsEffect(effect);

    QImage rendered(
        canvasSize, QImage::Format_ARGB32_Premultiplied);
    rendered.fill(Qt::transparent);
    QPainter painter(&rendered);
    scene.render(
        &painter,
        QRectF(rendered.rect()),
        scene.sceneRect());
    painter.end();
    return QPixmap::fromImage(rendered.copy(
        margin, margin, source.width(), source.height()));
}
}

ThemeBackgroundWidget::ThemeBackgroundWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("ThemeBackground"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    refreshFromTheme();
}

void ThemeBackgroundWidget::refreshFromTheme()
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    const QString imagePath = theme->backgroundImagePath();
    m_fitMode = theme->backgroundImageFit();
    m_imageOpacity = theme->backgroundImageOpacity();
    m_imageBlur = theme->backgroundImageBlur();
    const QPixmap source =
        imagePath.isEmpty() ? QPixmap() : QPixmap(imagePath);
    m_background = blurredBackground(source, m_imageBlur);
    if (!imagePath.isEmpty() && source.isNull()) {
        qWarning("Nebula Markdown Editor: cannot load theme background %s",
                 qPrintable(QFileInfo(imagePath).absoluteFilePath()));
    }
    update();
}

void ThemeBackgroundWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    const QColor background = DesignThemeManager::instance()->color(
        QStringLiteral("appBackground"), QColor(QStringLiteral("#0F1217")));
    painter.fillRect(rect(), background);
    if (m_background.isNull() || m_imageOpacity <= 0) {
        return;
    }

    painter.setOpacity(qBound(0, m_imageOpacity, 100) / 100.0);
    if (m_fitMode == QStringLiteral("tile")) {
        painter.drawTiledPixmap(rect(), m_background);
        return;
    }
    if (m_fitMode == QStringLiteral("contain")) {
        const QPixmap scaled = m_background.scaled(
            size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        painter.drawPixmap(
            QPoint((width() - scaled.width()) / 2,
                   (height() - scaled.height()) / 2),
            scaled);
        return;
    }

    const QPixmap scaled = m_background.scaled(
        size(), Qt::KeepAspectRatioByExpanding,
        Qt::SmoothTransformation);
    const QRect source(
        QPoint((scaled.width() - width()) / 2,
               (scaled.height() - height()) / 2),
        size());
    painter.drawPixmap(rect(), scaled, source);
}
