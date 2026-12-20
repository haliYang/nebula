#pragma once

#include <QObject>
#include <QString>
#include <QVariant>

class LivePreviewBridge final : public QObject
{
    Q_OBJECT

public:
    explicit LivePreviewBridge(QObject* parent = nullptr);

public slots:
    void editorReady();
    void contentChanged(
        const QString& stateId, const QString& text);
    void cursorChanged(int line, int column);
    void selectionUpdated(
        int anchor, int head, int popupX, int popupY);
    void updateHistoryState(bool canUndo, bool canRedo);
    void requestHostCommand(
        const QString& command, const QVariant& argument);
    void pasteImage(const QString& mimeType, const QString& base64);
    void openWikiLink(const QString& target);
    void openDocumentLink(const QString& target);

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
};
