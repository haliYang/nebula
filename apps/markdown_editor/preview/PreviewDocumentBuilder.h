#pragma once

#include <QString>

class PreviewDocumentBuilder final
{
public:
    static QString injectHeadingAnchors(
        const QString& html, int* nextHeadingIndex = nullptr);
    static QString webDocument(const QString& html);
    static QString fastWebDocument(const QString& html);
    static QString qmlFragment(
        const QString& html, int qmlViewportWidth);
    static QString qtDocument(const QString& html);
};
