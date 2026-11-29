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

enum class PreviewNavigationMode {
    Markdown,
    HtmlDocument,
    PdfDocument
};

class SafeMarkdownWebPage final : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

    void setNavigationMode(PreviewNavigationMode mode);
    void setAllowedRoot(const QUrl& root);

protected:
    bool acceptNavigationRequest(
        const QUrl& url,
        NavigationType type,
        bool isMainFrame) override;

private:
    PreviewNavigationMode m_mode =
        PreviewNavigationMode::Markdown;
    QUrl m_allowedRoot;
};
