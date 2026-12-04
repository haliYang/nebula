#pragma once

#include <QObject>

class MarkdownPreviewBridge final : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

public slots:
    void copyCode(const QString& text);

    void toggleTask(int taskIndex)
    {
        emit taskToggleRequested(taskIndex);
    }

    void exportMermaidSvg(
        const QString& svg, const QString& suggestedName)
    {
        emit mermaidExportRequested(svg, suggestedName);
    }

    void requestMorePreviewContent()
    {
        emit morePreviewContentRequested();
    }

    void openWikiLink(const QString& target)
    {
        emit wikiLinkActivated(target);
    }

    void openDocumentLink(const QString& target)
    {
        emit documentLinkActivated(target);
    }

    void openTableEditor(int tableIndex)
    {
        emit tableEditorRequested(tableIndex);
    }

    void reportCurrentHeading(int headingIndex)
    {
        emit currentHeadingChanged(headingIndex);
    }

    void reportScrollRatio(qreal ratio)
    {
        emit scrollRatioChanged(ratio);
    }

signals:
    void currentHeadingChanged(int headingIndex);
    void scrollRatioChanged(qreal ratio);
    void taskToggleRequested(int taskIndex);
    void mermaidExportRequested(
        const QString& svg, const QString& suggestedName);
    void morePreviewContentRequested();
    void wikiLinkActivated(const QString& target);
    void documentLinkActivated(const QString& target);
    void tableEditorRequested(int tableIndex);
};
