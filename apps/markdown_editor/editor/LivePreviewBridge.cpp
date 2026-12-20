#include "LivePreviewBridge.h"

LivePreviewBridge::LivePreviewBridge(QObject* parent)
    : QObject(parent)
{
}

void LivePreviewBridge::editorReady()
{
    emit ready();
}

void LivePreviewBridge::contentChanged(
    const QString& stateId, const QString& text)
{
    emit textChanged(stateId, text);
}

void LivePreviewBridge::cursorChanged(int line, int column)
{
    emit cursorMoved(line, column);
}

void LivePreviewBridge::selectionUpdated(
    int anchor, int head, int popupX, int popupY)
{
    emit selectionChanged(anchor, head, popupX, popupY);
}

void LivePreviewBridge::updateHistoryState(bool canUndo, bool canRedo)
{
    emit historyChanged(canUndo, canRedo);
}

void LivePreviewBridge::requestHostCommand(
    const QString& command, const QVariant& argument)
{
    emit hostCommandRequested(command, argument);
}

void LivePreviewBridge::pasteImage(
    const QString& mimeType, const QString& base64)
{
    emit imagePasted(mimeType, base64);
}

void LivePreviewBridge::openWikiLink(const QString& target)
{
    emit wikiLinkActivated(target);
}

void LivePreviewBridge::openDocumentLink(const QString& target)
{
    emit documentLinkActivated(target);
}
