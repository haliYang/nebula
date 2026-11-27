#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace Nebula::Plugin {

inline constexpr int kToolPluginApiVersion = 1;

struct ToolPluginDescriptor {
    QString id;
    QString name;
    QString description;
    QString executablePath;
    QStringList permissions;
};

struct ToolInvocationRequest {
    QString requestId;
    QString method = QStringLiteral("tools/call");
    QJsonObject arguments;
};

struct ToolInvocationResult {
    bool success = false;
    QJsonObject data;
    QString error;
};

} // namespace Nebula::Plugin

