#pragma once

#include <nebula/settings/AppSettings.h>

#include <QString>

namespace SharedAiConfig {

AppConfig load();
void save(const AppConfig& config);
QString conversationPath();

} // namespace SharedAiConfig
