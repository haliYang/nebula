#include "MarkdownPreviewBridge.h"

#include <QApplication>
#include <QClipboard>

void MarkdownPreviewBridge::copyCode(const QString& text)
{
    QApplication::clipboard()->setText(text);
}
