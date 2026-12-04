#pragma once

#include <QStringList>
#include <QUrl>
#include <QWidget>

class ExtensionBridge;
class QWebEngineProfile;
class QWebEngineView;

class WebExtensionPage final : public QWidget
{
    Q_OBJECT

public:
    WebExtensionPage(
        const QString& extensionId,
        const QString& title,
        const QUrl& entryUrl,
        const QString& rootDirectory,
        const QString& dataDirectory,
        const QStringList& permissions,
        QWidget* parent = nullptr,
        const QUrl& documentUrl = QUrl(),
        const QString& documentName = QString(),
        const QString& commandId = QString(),
        int documentAnchorPosition = -1,
        int documentSelectionStart = -1,
        int documentSelectionEnd = -1);

    void focusContent();

signals:
    void titleChanged(const QString& title);
    void markdownInsertionRequested(const QString& markdown);
    void documentReplacementRequested(
        int start,
        int end,
        const QString& expectedSha256,
        const QString& replacement);
    void statusMessage(const QString& message);

private:
    void installWebChannel();
    void saveFile(
        const QString& suggestedName,
        const QString& mimeType,
        const QByteArray& data);

    QString m_extensionId;
    QString m_rootDirectory;
    QWebEngineProfile* m_profile = nullptr;
    QWebEngineView* m_view = nullptr;
    ExtensionBridge* m_bridge = nullptr;
};
