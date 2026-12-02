#pragma once

#include <QString>

class PreviewDocumentBuilder final
{
public:
    static QString injectHeadingAnchors(
        const QString& html, int* nextHeadingIndex = nullptr);
    static QString webDocument(
        const QString& html, bool embedBackgroundImage = true);
    static QString fastWebDocument(
        const QString& html, bool embedBackgroundImage = false);
    static QString qtDocument(
        const QString& html,
        bool enhanceForRichText = true);
    static QString structuredSourceDocument(
        const QString& source,
        const QString& language,
        const QString& diagnostic,
        bool valid);
};
