#pragma once

#include <QColor>
#include <QFont>
#include <QJsonObject>
#include <QString>

struct EditorThemeStyle {
    QColor background;
    QColor surface;
    QColor raised;
    QColor input;
    QColor text;
    QColor muted;
    QColor border;
    QColor borderStrong;
    QColor accent;
    QColor accentHover;
    QColor accentPressed;
    QColor selection;
    QColor scrollbar;
    QColor scrollbarHover;
    QColor hover;
    QColor codeBackground;
    QColor codeText;
    QColor success;
    QColor chromeBackground;
    QString sansFamily;
    QString monoFamily;
    QString smallSize;
    QString bodySize;
    QString codeSize;
    QString radius;
    QString stylesheet;
    QFont editorFont;
    bool darkTheme = true;

    static EditorThemeStyle load();
    static EditorThemeStyle loadPalette();
    QJsonObject liveEditorTheme() const;
};
