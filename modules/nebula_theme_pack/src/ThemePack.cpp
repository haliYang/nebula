#include "nebula/theme/ThemePack.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <algorithm>

namespace Nebula::Theme {

QVector<ThemePackTheme> ThemePackLoader::scan(
    const QStringList& roots, QStringList* errors)
{
    QVector<ThemePackTheme> result;
    QSet<QString> visitedRoots;
    for (const QString& rootPath : roots) {
        const QString canonical = QFileInfo(rootPath).canonicalFilePath();
        const QString key = canonical.isEmpty()
            ? QFileInfo(rootPath).absoluteFilePath() : canonical;
        if (key.isEmpty() || visitedRoots.contains(key)) {
            continue;
        }
        visitedRoots.insert(key);

        const QDir root(rootPath);
        if (!root.exists()) {
            continue;
        }
        const QFileInfoList packs = root.entryInfoList(
            QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo& packInfo : packs) {
            const QDir packDirectory(packInfo.absoluteFilePath());
            QFile manifestFile(packDirectory.filePath(
                QStringLiteral("theme-pack.json")));
            if (!manifestFile.open(QIODevice::ReadOnly)) {
                continue;
            }
            QJsonParseError parseError;
            const QJsonDocument document =
                QJsonDocument::fromJson(manifestFile.readAll(), &parseError);
            if (parseError.error != QJsonParseError::NoError
                || !document.isObject()) {
                if (errors) {
                    errors->append(QStringLiteral("主题包清单解析失败：%1")
                        .arg(manifestFile.fileName()));
                }
                continue;
            }
            const QJsonObject manifest = document.object();
            if (manifest.value(QStringLiteral("themePackVersion")).toInt(-1)
                != 1) {
                continue;
            }
            const QString packId =
                manifest.value(QStringLiteral("id")).toString();
            for (const QJsonValue& value :
                 manifest.value(QStringLiteral("themes")).toArray()) {
                if (!value.isObject()) {
                    continue;
                }
                const QJsonObject object = value.toObject();
                ThemePackTheme theme;
                theme.id =
                    object.value(QStringLiteral("id")).toString().trimmed();
                theme.name =
                    object.value(QStringLiteral("name")).toString().trimmed();
                theme.description =
                    object.value(QStringLiteral("description")).toString();
                theme.mode =
                    object.value(QStringLiteral("mode"))
                        .toString(QStringLiteral("default"));
                theme.packId = packId;

                QString file =
                    object.value(QStringLiteral("file")).toString();
                QString background =
                    object.value(QStringLiteral("backgroundImage")).toString();
                if (!file.startsWith(QStringLiteral(":/"))
                    && !QFileInfo(file).isAbsolute()) {
                    file = packDirectory.filePath(file);
                }
                if (!background.isEmpty()
                    && !background.startsWith(QStringLiteral(":/"))
                    && !QFileInfo(background).isAbsolute()) {
                    background = packDirectory.filePath(background);
                }
                theme.filePath = file;
                theme.backgroundImagePath = background;
                theme.backgroundImageFit =
                    object.value(QStringLiteral("backgroundImageFit"))
                        .toString(QStringLiteral("cover"));
                theme.backgroundImageOpacity =
                    object.contains(QStringLiteral("backgroundImageOpacity"))
                        ? object.value(
                            QStringLiteral("backgroundImageOpacity")).toInt()
                        : -1;
                theme.backgroundImageBlur =
                    object.contains(QStringLiteral("backgroundImageBlur"))
                        ? object.value(
                            QStringLiteral("backgroundImageBlur")).toInt()
                        : -1;
                theme.panelOpacity =
                    object.contains(QStringLiteral("panelOpacity"))
                        ? object.value(QStringLiteral("panelOpacity")).toInt()
                        : -1;
                if (theme.id.isEmpty() || theme.name.isEmpty()
                    || !QFile::exists(theme.filePath)) {
                    continue;
                }

                auto existing = std::find_if(
                    result.begin(), result.end(),
                    [&theme](const ThemePackTheme& item) {
                        return item.id == theme.id;
                    });
                if (existing == result.end()) {
                    result.append(theme);
                } else {
                    *existing = theme;
                }
            }
        }
    }
    return result;
}

} // namespace Nebula::Theme

