#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariant>

class LivePreviewBridge;
class QWebEngineView;
class QWidget;

class WebEngineMarkdownEditor final : public QObject
{
    Q_OBJECT

public:
    explicit WebEngineMarkdownEditor(
        QWidget* viewParent, QObject* parent = nullptr);

    QWidget* widget() const;
    QWebEngineView* view() const;
    bool isReady() const;

    void setDocument(
        const QString& stateId,
        const QString& text,
        const QUrl& baseUrl,
        const QJsonObject& theme);
    void setTheme(const QJsonObject& theme);
    void focus();
    void applyCommand(
        const QString& command,
        const QVariant& argument = QVariant());
    void flush();
    void removeState(const QString& stateId);

signals:
    void ready();
    void textChanged(
        const QString& stateId, const QString& text);
    void cursorMoved(int line, int column);
    void wikiLinkActivated(const QString& target);
    void documentLinkActivated(const QString& target);

private:
    void sendDocument();
    void runEditorCall(
        const QString& function,
        const QJsonArray& arguments);

    QWebEngineView* m_view = nullptr;
    LivePreviewBridge* m_bridge = nullptr;
    QString m_pendingText;
    QString m_pendingStateId;
    QUrl m_pendingBaseUrl;
    QJsonObject m_theme;
    bool m_pageLoaded = false;
    bool m_editorReady = false;
};
