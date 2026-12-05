#pragma once

#include <QString>

class QTranslator;

namespace AppLanguage {

QString normalizePreference(const QString& preference);
QString resolvedLocale(const QString& preference);
QString localeLabel(const QString& locale);
bool install(QTranslator& translator, const QString& preference);

} // namespace AppLanguage
