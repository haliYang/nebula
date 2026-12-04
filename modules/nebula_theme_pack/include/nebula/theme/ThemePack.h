#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace Nebula::Theme {

struct ThemePackTheme {
    QString id;
    QString name;
    QString description;
    QString filePath;
    QString mode = QStringLiteral("default");
    QString backgroundImagePath;
    QString backgroundImageFit = QStringLiteral("cover");
    int backgroundImageOpacity = -1;
    int backgroundImageBlur = -1;
    int panelOpacity = -1;
    QString packId;
};

/**
 * @brief ThemePack 清单扫描器，不依赖任何 Widget/QML 宿主。
 *
 * 相对主题文件和背景图路径会按主题包目录解析。重复主题 ID 以后扫描到的包
 * 为准，让外部资源覆盖内置回退定义。
 */
class ThemePackLoader
{
public:
    static QVector<ThemePackTheme> scan(
        const QStringList& roots,
        QStringList* errors = nullptr);
};

} // namespace Nebula::Theme

