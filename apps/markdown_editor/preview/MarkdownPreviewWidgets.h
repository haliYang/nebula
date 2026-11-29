#pragma once

#include <QTextBrowser>
#include <QWebEnginePage>

class MarkdownPreviewBrowser final : public QTextBrowser
{
public:
    using QTextBrowser::QTextBrowser;

protected:
    QVariant loadResource(int type, const QUrl& name) override;
};

class SafeMarkdownWebPage final : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

protected:
    bool acceptNavigationRequest(
        const QUrl& url,
        NavigationType type,
        bool isMainFrame) override;
};
