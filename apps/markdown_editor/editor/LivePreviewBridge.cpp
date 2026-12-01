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

void LivePreviewBridge::openWikiLink(const QString& target)
{
    emit wikiLinkActivated(target);
}

void LivePreviewBridge::openDocumentLink(const QString& target)
{
    emit documentLinkActivated(target);
}
