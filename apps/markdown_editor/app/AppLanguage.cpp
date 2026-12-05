#include "AppLanguage.h"

#include <nebula/settings/AppSettings.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QTranslator>

namespace {
const QString kEnglishTranslation =
    QStringLiteral("nebula_markdown_editor_en_US");
}

QString AppLanguage::normalizePreference(const QString& preference)
{
    return AppPresets::normalizeInterfaceLanguage(preference);
}

QString AppLanguage::resolvedLocale(const QString& preference)
{
    const QString normalized = normalizePreference(preference);
    if (normalized != QStringLiteral("system")) {
        return normalized;
    }
    return QLocale::system().language() == QLocale::Chinese
        ? QStringLiteral("zh_CN") : QStringLiteral("en_US");
}

QString AppLanguage::localeLabel(const QString& locale)
{
    return AppPresets::interfaceLanguageLabel(locale);
}

bool AppLanguage::install(
    QTranslator& translator, const QString& preference)
{
    const QString locale = resolvedLocale(preference);
    QLocale::setDefault(QLocale(locale));
    if (locale == QStringLiteral("zh_CN")) {
        return false;
    }

    const QString appDirectory =
        QCoreApplication::applicationDirPath();
    QStringList translationDirectories;
    const QString environmentDirectory =
        qEnvironmentVariable("NEBULA_TRANSLATIONS_DIR").trimmed();
    if (!environmentDirectory.isEmpty()) {
        translationDirectories.append(environmentDirectory);
    }
    translationDirectories.append(
        QDir(appDirectory).filePath(QStringLiteral("translations")));
    translationDirectories.append(appDirectory);

    for (const QString& directory : translationDirectories) {
        if (!QFileInfo(directory).isDir()) {
            continue;
        }
        if (translator.load(kEnglishTranslation, directory)) {
            QCoreApplication::installTranslator(&translator);
            return true;
        }
    }
    return false;
}
