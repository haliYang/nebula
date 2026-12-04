#include "EditorThemeStyle.h"

#include <nebula/theme/widget/DesignThemeManager.h>

#include <QFile>
#include <QUrl>

namespace {
QColor themeColor(const QString& token, const char* fallback)
{
    return DesignThemeManager::instance()->color(
        token, QColor(QString::fromLatin1(fallback)));
}

QColor themeColor(const QString& token, const QColor& fallback)
{
    return DesignThemeManager::instance()->color(token, fallback);
}

QString rgbaColor(QColor color, int alpha)
{
    color.setAlpha(qBound(0, alpha, 255));
    return QStringLiteral("rgba(%1,%2,%3,%4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(color.alpha());
}

QString loadTextResource(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

QString backgroundImageUrl(const QString& path)
{
    if (path.isEmpty()) {
        return QString();
    }
    if (path.startsWith(QStringLiteral(":/"))) {
        return QUrl(QStringLiteral("qrc") + path).toString(
            QUrl::FullyEncoded);
    }
    if (path.startsWith(QStringLiteral("qrc:/"))) {
        return QUrl(path).toString(QUrl::FullyEncoded);
    }
    return QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
}
} // namespace

EditorThemeStyle EditorThemeStyle::loadPalette()
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    EditorThemeStyle style;
    style.background = themeColor(
        QStringLiteral("appBackground"), "#0F1217");
    style.surface = themeColor(
        QStringLiteral("appSurface"), "#181D24");
    style.raised = themeColor(
        QStringLiteral("appSurfaceRaised"), "#202833");
    style.input = themeColor(
        QStringLiteral("appInput"), "#111820");
    style.text = themeColor(
        QStringLiteral("appText"), "#E8EDF5");
    style.muted = themeColor(
        QStringLiteral("appTextMuted"), "#9AA7B8");
    style.border = themeColor(
        QStringLiteral("appBorder"), "#344052");
    style.borderStrong = themeColor(
        QStringLiteral("appBorderStrong"), "#4A586C");
    style.accent = themeColor(
        QStringLiteral("appAccent"), "#84B4FF");
    style.accentHover = themeColor(
        QStringLiteral("appAccentHover"), style.accent);
    style.accentPressed = themeColor(
        QStringLiteral("appAccentPressed"), style.accent);
    style.selection = themeColor(
        QStringLiteral("appSelection"), "#29445F");
    style.scrollbar = themeColor(
        QStringLiteral("appScrollbar"), style.border);
    style.scrollbarHover = themeColor(
        QStringLiteral("appScrollbarHover"), style.borderStrong);
    style.hover = themeColor(
        QStringLiteral("appHover"), style.raised);
    style.codeBackground = themeColor(
        QStringLiteral("appCodeSurface"), "#111827");
    style.codeText = themeColor(
        QStringLiteral("appCodeText"), "#F9A8D4");
    style.success = themeColor(
        QStringLiteral("appSuccess"), "#76D7B3");
    style.chromeBackground = themeColor(
        QStringLiteral("appSidebar"),
        style.background.darker(115));

    style.darkTheme =
        style.background.lightnessF() < 0.5;
    style.sansFamily = theme->stringValue(
        QStringLiteral("typography.familySans"),
        QStringLiteral("Microsoft YaHei UI"));
    style.monoFamily = theme->stringValue(
        QStringLiteral("typography.familyMono"),
        QStringLiteral("Consolas"));
    style.smallSize = theme->stringValue(
        QStringLiteral("typography.sizeSmall"),
        QStringLiteral("8.5pt"));
    style.bodySize = theme->stringValue(
        QStringLiteral("typography.sizeBody"),
        QStringLiteral("10pt"));
    style.codeSize = theme->stringValue(
        QStringLiteral("typography.sizeCode"),
        QStringLiteral("10pt"));
    style.radius = theme->stringValue(
        QStringLiteral("dimension.radiusSmall"),
        QStringLiteral("7px"));
    return style;
}

EditorThemeStyle EditorThemeStyle::load()
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    EditorThemeStyle style = loadPalette();
    const bool hasImage = theme->hasBackgroundImage();
    const int panelAlpha = hasImage
        ? qBound(72, qRound(theme->panelOpacity() * 2.55), 235)
        : 255;
    const int toolbarAlpha = hasImage
        ? qBound(112, panelAlpha + 16, 235) : 255;
    const int chromeAlpha = hasImage
        ? qBound(96, panelAlpha + 8, 235) : 255;
    const QString paneSurface =
        rgbaColor(style.surface, panelAlpha);
    const QString editorSurface =
        rgbaColor(style.input, panelAlpha);
    const QString toolbarSurface =
        rgbaColor(style.raised, toolbarAlpha);
    const QString chromeSurface =
        rgbaColor(style.chromeBackground, chromeAlpha);
    const QString editorPaneSurface = hasImage
        ? QStringLiteral("transparent")
        : rgbaColor(style.surface, 255);
    const QString rootBackground = hasImage
        ? QStringLiteral("transparent")
        : style.background.name();

    style.stylesheet = theme->applicationStyleSheet();
    style.stylesheet += loadTextResource(
        QStringLiteral(
            ":/markdown-editor/resources/editor.qss"));
    style.stylesheet.replace(
        QStringLiteral("@ROOT_BG@"), rootBackground);
    style.stylesheet.replace(
        QStringLiteral("@BACKGROUND@"),
        style.background.name());
    style.stylesheet.replace(
        QStringLiteral("@TOOLBAR_BG@"), toolbarSurface);
    style.stylesheet.replace(
        QStringLiteral("@CHROME_BG@"), chromeSurface);
    style.stylesheet.replace(
        QStringLiteral("@PANE_BG@"), paneSurface);
    style.stylesheet.replace(
        QStringLiteral("@EDITOR_PANE_BG@"),
        editorPaneSurface);
    style.stylesheet.replace(
        QStringLiteral("@HEADER_BG@"),
        rgbaColor(style.raised, toolbarAlpha));
    style.stylesheet.replace(
        QStringLiteral("@EDITOR_BG@"), editorSurface);
    style.stylesheet.replace(
        QStringLiteral("@RAISED@"), style.raised.name());
    style.stylesheet.replace(
        QStringLiteral("@TEXT@"), style.text.name());
    style.stylesheet.replace(
        QStringLiteral("@MUTED@"), style.muted.name());
    style.stylesheet.replace(
        QStringLiteral("@ACCENT_HOVER@"),
        style.accentHover.name());
    style.stylesheet.replace(
        QStringLiteral("@ACCENT_PRESSED@"),
        style.accentPressed.name());
    style.stylesheet.replace(
        QStringLiteral("@ACCENT@"), style.accent.name());
    style.stylesheet.replace(
        QStringLiteral("@BORDER@"), style.border.name());
    style.stylesheet.replace(
        QStringLiteral("@SELECTION@"),
        style.selection.name());
    style.stylesheet.replace(
        QStringLiteral("@HOVER@"), style.hover.name());
    style.stylesheet.replace(
        QStringLiteral("@SCROLLBAR@"),
        style.scrollbar.name());
    style.stylesheet.replace(
        QStringLiteral("@SCROLLBAR_HOVER@"),
        style.scrollbarHover.name());
    style.stylesheet.replace(
        QStringLiteral("@SANS@"),
        QStringLiteral("'%1'").arg(style.sansFamily));
    style.stylesheet.replace(
        QStringLiteral("@MONO@"),
        QStringLiteral("'%1'").arg(style.monoFamily));
    style.stylesheet.replace(
        QStringLiteral("@SMALL_SIZE@"), style.smallSize);
    style.stylesheet.replace(
        QStringLiteral("@CODE_SIZE@"), style.codeSize);
    style.stylesheet.replace(
        QStringLiteral("@RADIUS@"), style.radius);
    style.stylesheet.replace(
        QStringLiteral("@BORDER_STRONG@"),
        style.borderStrong.name());
    style.stylesheet.replace(
        QStringLiteral("@BODY_SIZE@"), style.bodySize);
    style.stylesheet.replace(
        QStringLiteral("@CODE_BG@"),
        style.codeBackground.name());
    style.stylesheet.replace(
        QStringLiteral("@CODE_TEXT@"),
        style.codeText.name());

    style.editorFont = QFont(style.monoFamily);
    QString editorSize = style.codeSize;
    editorSize.remove(
        QStringLiteral("pt"), Qt::CaseInsensitive);
    bool sizeOk = false;
    const int editorPointSize = editorSize.toInt(&sizeOk);
    style.editorFont.setPointSize(
        sizeOk ? editorPointSize : 10);
    return style;
}

QJsonObject EditorThemeStyle::liveEditorTheme() const
{
    DesignThemeManager* theme = DesignThemeManager::instance();
    QJsonObject result;
    result.insert(QStringLiteral("darkTheme"), darkTheme);
    result.insert(
        QStringLiteral("background"),
        theme->hasBackgroundImage()
            ? rgbaColor(
                  input,
                  qBound(72, qRound(theme->panelOpacity() * 2.55), 235))
            : input.name());
    result.insert(
        QStringLiteral("backgroundImage"),
        backgroundImageUrl(theme->backgroundImagePath()));
    result.insert(
        QStringLiteral("backgroundImageOpacity"),
        theme->backgroundImageOpacity() / 100.0);
    result.insert(
        QStringLiteral("backgroundBase"), background.name());
    result.insert(QStringLiteral("surface"), surface.name());
    result.insert(QStringLiteral("text"), text.name());
    result.insert(QStringLiteral("muted"), muted.name());
    result.insert(QStringLiteral("accent"), accent.name());
    result.insert(QStringLiteral("selection"), selection.name());
    result.insert(QStringLiteral("border"), border.name());
    result.insert(QStringLiteral("codeSurface"), codeBackground.name());
    result.insert(QStringLiteral("codeText"), codeText.name());
    result.insert(QStringLiteral("scrollbar"), scrollbar.name());
    result.insert(QStringLiteral("scrollbarHover"), scrollbarHover.name());
    result.insert(QStringLiteral("sansFamily"), sansFamily);
    result.insert(QStringLiteral("monoFamily"), monoFamily);
    result.insert(QStringLiteral("bodySize"), bodySize);
    return result;
}
