#include "PreviewThemeStyle.h"

#include "PreviewCoordinator.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QColor>
#include <QImage>
#include <QPixmap>

namespace {
QColor themeColor(const QString& token, const char* fallback)
{
    return DesignThemeManager::instance()->color(
        token, QColor(QString::fromLatin1(fallback)));
}

int pointTokenToPixels(const QString& value, int fallbackPixels)
{
    QString copy = value;
    copy.remove(QStringLiteral("pt"), Qt::CaseInsensitive);
    bool ok = false;
    const qreal points = copy.trimmed().toDouble(&ok);
    return ok && points > 0
        ? qMax(1, qRound(points * 4.0 / 3.0))
        : fallbackPixels;
}
} // namespace

PreviewStyle PreviewThemeStyle::load(bool darkTheme)
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    PreviewStyle style;
    style.surface = themeColor(
        QStringLiteral("appSurface"), "#181D24");
    style.backgroundBase = themeColor(
        QStringLiteral("appBackground"), "#0F1217");
    style.background = theme->hasBackgroundImage()
        ? themeColor(QStringLiteral("appInput"), "#111820")
        : style.surface;
    const QString backgroundPath = theme->backgroundImagePath();
    static QString cachedBackgroundPath;
    static QImage cachedBackgroundImage;
    if (cachedBackgroundPath != backgroundPath) {
        cachedBackgroundPath = backgroundPath;
        cachedBackgroundImage = QPixmap(backgroundPath).toImage();
    }
    style.backgroundImage = cachedBackgroundImage;
    style.backgroundImageSource = backgroundPath.isEmpty()
        ? QString()
        : QStringLiteral(
              "image://nebulaPreviewBackground/%1")
              .arg(qHash(backgroundPath));
    style.backgroundImagePath = backgroundPath;
    if (theme->hasBackgroundImage()) {
        style.backgroundImageOpacity =
            theme->backgroundImageOpacity() / 100.0;
        style.background.setAlpha(qBound(
            72, qRound(theme->panelOpacity() * 2.55), 235));
    }
    style.text = themeColor(
        QStringLiteral("appText"), "#E8EDF5");
    style.muted = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8");
    style.accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF");
    style.selection = themeColor(
        QStringLiteral("appSelection"), "#29445F");
    style.codeSurface = themeColor(
        QStringLiteral("appCodeSurface"), "#111827");
    style.codeText = themeColor(
        QStringLiteral("appCodeText"), "#F9A8D4");
    style.border = themeColor(
        QStringLiteral("appBorder"), "#344052");
    style.success = themeColor(
        QStringLiteral("appSuccess"), "#76D7B3");
    style.error = themeColor(
        QStringLiteral("appError"), "#FFAAA8");
    style.sansFamily = theme->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    style.monoFamily = theme->stringValue(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"));
    style.bodySize = theme->stringValue(
        QStringLiteral("typography.sizeBody"),
        QStringLiteral("10pt"));
    style.bodyPixelSize =
        pointTokenToPixels(style.bodySize, 14);
    style.codePixelSize = pointTokenToPixels(
        theme->stringValue(
            QStringLiteral("typography.sizeCode"),
            QStringLiteral("10pt")),
        13);
    style.darkTheme = darkTheme;
    return style;
}
