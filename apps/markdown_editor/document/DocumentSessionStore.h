#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

struct DocumentSessionTab {
    QString type;
    QString conversationId;
    QString extensionId;
    QString title;
    QString filePath;
    QString content;
    QString savedContent;
    int cursor = 0;
    int scroll = 0;
    qreal previewScrollRatio = 0.0;
    bool dirty = false;
};

struct DocumentSessionData {
    int version = 2;
    int activeTab = 0;
    int layoutMode = 2;
    QString themeId;
    QByteArray windowState;
    QByteArray windowGeometry;
    QVector<DocumentSessionTab> tabs;
};

class DocumentSessionStore final
{
public:
    explicit DocumentSessionStore(QString filePath = defaultFilePath());

    QString filePath() const;
    bool load(
        DocumentSessionData* session,
        QString* error = nullptr) const;
    bool save(
        const DocumentSessionData& session,
        QString* error = nullptr) const;

    static QString defaultFilePath();

private:
    QString m_filePath;
};
