#pragma once

#include "../webengine_suite/WebEngineSuiteApi.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariant>

class LivePreviewBridge;
class QPlainTextEdit;
class QWebEngineView;
class QWidget;

class WebEngineMarkdownEditor final
    : public QObject
    , public Nebula::WebEngineSuite::LiveEditorBackend
{
    Q_OBJECT

public:
    explicit WebEngineMarkdownEditor(
        QWidget* viewParent, QObject* parent = nullptr);

    QObject* object() override;
    QWidget* widget() const override;
    QWebEngineView* view() const;
    bool isReady() const override;

    void setDocument(
        const QString& stateId,
        const QString& text,
        const QUrl& baseUrl,
        const QJsonObject& theme) override;
    void setTheme(const QJsonObject& theme) override;
    void focus() override;
    void scrollToSourceLine(
        int line, int lineCount) override;
    void applyCommand(
        const QString& command,
        const QVariant& argument = QVariant()) override;
    void flush() override;
    void removeState(const QString& stateId) override;

signals:
    void ready();
    void textChanged(
        const QString& stateId, const QString& text);
    void cursorMoved(int line, int column);
    void selectionChanged(
        int anchor, int head, int popupX, int popupY);
    void historyChanged(bool canUndo, bool canRedo);
    void hostCommandRequested(
        const QString& command, const QVariant& argument);
    void imagePasted(
        const QString& mimeType, const QString& base64);
    void wikiLinkActivated(const QString& target);
    void documentLinkActivated(const QString& target);

private:
    void sendDocument();
    void syncFixedScrollbarMetrics();
    void runEditorCall(
        const QString& function,
        const QJsonArray& arguments);

#ifdef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
    QPlainTextEdit* m_liteEditor = nullptr;
#else
    QWebEngineView* m_view = nullptr;
    LivePreviewBridge* m_bridge = nullptr;
#endif
    QString m_pendingText;
    QString m_pendingStateId;
    QUrl m_pendingBaseUrl;
    QJsonObject m_theme;
    bool m_pageLoaded = false;
    bool m_editorReady = false;
};
