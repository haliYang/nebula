#include "WebMarkdownBridge.h"

#include <QApplication>
#include <QClipboard>

WebMarkdownBridge::WebMarkdownBridge(QObject* parent)
    : QObject(parent)
{
}

void WebMarkdownBridge::copyCode(const QString& text)
{
    QApplication::clipboard()->setText(text);
}

void WebMarkdownBridge::notifyContentChanged()
{
    emit contentChanged();
}


