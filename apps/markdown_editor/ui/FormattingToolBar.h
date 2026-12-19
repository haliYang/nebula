#pragma once

#include <QToolBar>
#include <QHash>
#include <QVector>

#include <functional>

class MarkdownEditorCommands;
class QAction;

class FormattingToolBar final : public QToolBar
{
    Q_OBJECT

public:
    FormattingToolBar(
        MarkdownEditorCommands* commands,
        std::function<QString()> currentFilePath,
        QWidget* parent = nullptr);

    void setSaveAction(QAction* action);
    void refreshIcons();

    QAction* boldAction() const;
    QAction* undoAction() const;
    QAction* redoAction() const;
    QAction* italicAction() const;
    QAction* strikeAction() const;
    QAction* inlineCodeAction() const;
    QAction* highlightAction() const;
    QAction* linkAction() const;
    QAction* wikiLinkAction() const;
    QAction* imageAction() const;
    QAction* headingAction(int level) const;
    QAction* quoteAction() const;
    QAction* bulletAction() const;
    QAction* orderedAction() const;
    QAction* taskAction() const;
    QAction* codeBlockAction() const;
    QAction* tableAction() const;
    QAction* ruleAction() const;
    QAction* aiDocumentAction() const;

signals:
    void aiDocumentRequested();

private:
    QAction* addIconAction(
        const QString& text,
        const QString& toolTip,
        const QString& iconName);
    void bindIcon(QAction* action, const QString& iconName);

    MarkdownEditorCommands* m_commands = nullptr;
    std::function<QString()> m_currentFilePath;
    QAction* m_saveAction = nullptr;
    QAction* m_undoAction = nullptr;
    QAction* m_redoAction = nullptr;
    QAction* m_boldAction = nullptr;
    QAction* m_italicAction = nullptr;
    QAction* m_strikeAction = nullptr;
    QAction* m_inlineCodeAction = nullptr;
    QAction* m_highlightAction = nullptr;
    QAction* m_linkAction = nullptr;
    QAction* m_wikiLinkAction = nullptr;
    QAction* m_imageAction = nullptr;
    QVector<QAction*> m_headingActions;
    QAction* m_quoteAction = nullptr;
    QAction* m_bulletAction = nullptr;
    QAction* m_orderedAction = nullptr;
    QAction* m_taskAction = nullptr;
    QAction* m_codeBlockAction = nullptr;
    QAction* m_tableAction = nullptr;
    QAction* m_ruleAction = nullptr;
    QAction* m_aiDocumentAction = nullptr;
    QHash<QAction*, QString> m_icons;
};
