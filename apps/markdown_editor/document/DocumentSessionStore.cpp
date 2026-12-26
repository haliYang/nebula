#include "DocumentSessionStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

#include <utility>

DocumentSessionStore::DocumentSessionStore(QString filePath)
    : m_filePath(std::move(filePath))
{
}

QString DocumentSessionStore::filePath() const
{
    return m_filePath;
}

bool DocumentSessionStore::load(
    DocumentSessionData* session, QString* error) const
{
    if (!session) {
        return false;
    }
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document =
        QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError
        || !document.isObject()) {
        if (error) {
            *error = parseError.errorString();
        }
        return false;
    }

    const QJsonObject root = document.object();
    DocumentSessionData parsed;
    parsed.version = root.value(QStringLiteral("version")).toInt(2);
    parsed.activeTab =
        root.value(QStringLiteral("activeTab")).toInt();
    parsed.layoutMode =
        root.value(QStringLiteral("layoutMode")).toInt(2);
    parsed.secondaryLayoutMode =
        root.value(
                QStringLiteral("secondaryLayoutMode"))
            .toInt(parsed.layoutMode);
    parsed.secondaryActiveTab =
        root.value(
                QStringLiteral("secondaryActiveTab"))
            .toInt(-1);
    parsed.activeView =
        root.value(QStringLiteral("activeView")).toInt(0);
    parsed.themeId =
        root.value(QStringLiteral("themeId")).toString();
    parsed.windowState = QByteArray::fromBase64(
        root.value(QStringLiteral("windowState"))
            .toString().toLatin1());
    parsed.windowGeometry = QByteArray::fromBase64(
        root.value(QStringLiteral("windowGeometry"))
            .toString().toLatin1());
    parsed.documentViewSplitterState = QByteArray::fromBase64(
        root.value(
                QStringLiteral("documentViewSplitterState"))
            .toString().toLatin1());
    parsed.secondarySurfaceSplitterState =
        QByteArray::fromBase64(
            root.value(
                    QStringLiteral(
                        "secondarySurfaceSplitterState"))
                .toString().toLatin1());
    const QJsonArray secondaryOrder =
        root.value(QStringLiteral("secondaryOrder")).toArray();
    parsed.secondaryOrder.reserve(secondaryOrder.size());
    for (const QJsonValue& value : secondaryOrder) {
        parsed.secondaryOrder.append(value.toInt(-1));
    }

    const QJsonArray tabs =
        root.value(QStringLiteral("tabs")).toArray();
    parsed.tabs.reserve(tabs.size());
    for (const QJsonValue& value : tabs) {
        const QJsonObject object = value.toObject();
        DocumentSessionTab tab;
        tab.type = object.value(QStringLiteral("type")).toString();
        tab.conversationId =
            object.value(QStringLiteral("conversationId")).toString();
        tab.extensionId =
            object.value(QStringLiteral("extensionId")).toString();
        tab.title = object.value(QStringLiteral("title")).toString();
        tab.filePath =
            object.value(QStringLiteral("filePath")).toString();
        tab.content =
            object.value(QStringLiteral("content")).toString();
        tab.savedContent =
            object.value(QStringLiteral("savedContent")).toString();
        tab.cursor =
            object.value(QStringLiteral("cursor")).toInt();
        tab.scroll =
            object.value(QStringLiteral("scroll")).toInt();
        tab.previewScrollRatio = qBound(
            0.0,
            object.value(
                QStringLiteral("previewScrollRatio")).toDouble(),
            1.0);
        tab.dirty =
            object.value(QStringLiteral("dirty")).toBool();
        parsed.tabs.append(tab);
    }
    *session = std::move(parsed);
    return true;
}

bool DocumentSessionStore::save(
    const DocumentSessionData& session, QString* error) const
{
    QJsonArray tabs;
    for (const DocumentSessionTab& tab : session.tabs) {
        QJsonObject object;
        object.insert(QStringLiteral("type"), tab.type);
        object.insert(
            QStringLiteral("conversationId"), tab.conversationId);
        object.insert(
            QStringLiteral("extensionId"), tab.extensionId);
        object.insert(QStringLiteral("title"), tab.title);
        object.insert(QStringLiteral("filePath"), tab.filePath);
        if (!tab.content.isNull() || !tab.savedContent.isNull()) {
            object.insert(QStringLiteral("content"), tab.content);
            object.insert(
                QStringLiteral("savedContent"), tab.savedContent);
        }
        object.insert(QStringLiteral("cursor"), tab.cursor);
        object.insert(QStringLiteral("scroll"), tab.scroll);
        object.insert(
            QStringLiteral("previewScrollRatio"),
            qBound(0.0, tab.previewScrollRatio, 1.0));
        object.insert(QStringLiteral("dirty"), tab.dirty);
        tabs.append(object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), session.version);
    root.insert(QStringLiteral("activeTab"), session.activeTab);
    root.insert(QStringLiteral("layoutMode"), session.layoutMode);
    root.insert(
        QStringLiteral("secondaryLayoutMode"),
        session.secondaryLayoutMode);
    root.insert(
        QStringLiteral("secondaryActiveTab"),
        session.secondaryActiveTab);
    root.insert(
        QStringLiteral("activeView"), session.activeView);
    root.insert(QStringLiteral("themeId"), session.themeId);
    root.insert(
        QStringLiteral("windowState"),
        QString::fromLatin1(session.windowState.toBase64()));
    root.insert(
        QStringLiteral("windowGeometry"),
        QString::fromLatin1(session.windowGeometry.toBase64()));
    root.insert(
        QStringLiteral("documentViewSplitterState"),
        QString::fromLatin1(
            session.documentViewSplitterState.toBase64()));
    root.insert(
        QStringLiteral("secondarySurfaceSplitterState"),
        QString::fromLatin1(
            session.secondarySurfaceSplitterState.toBase64()));
    QJsonArray secondaryOrder;
    for (int index : session.secondaryOrder) {
        secondaryOrder.append(index);
    }
    root.insert(
        QStringLiteral("secondaryOrder"), secondaryOrder);
    root.insert(QStringLiteral("tabs"), tabs);

    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error) {
            *error = file.errorString();
        }
        return false;
    }
    return true;
}

QString DocumentSessionStore::defaultFilePath()
{
    const QString overridePath =
        qEnvironmentVariable("NEBULA_MARKDOWN_SESSION_FILE").trimmed();
    if (!overridePath.isEmpty()) {
        return overridePath;
    }
    return QDir(QStandardPaths::writableLocation(
                    QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("open-tabs.json"));
}
