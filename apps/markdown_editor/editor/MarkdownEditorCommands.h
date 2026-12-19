#pragma once

#include <QObject>
#include <QString>

class QPlainTextEdit;
class QWidget;

class MarkdownEditorCommands final : public QObject
{
    Q_OBJECT

public:
    explicit MarkdownEditorCommands(
        QPlainTextEdit* editor,
        QWidget* dialogParent,
        QObject* parent = nullptr);

    void wrapSelection(const QString& before,
                       const QString& after,
                       const QString& placeholder);
    void undo();
    void redo();
    bool canUndo() const;
    bool canRedo() const;
    void refreshHistoryState();
    void applyHighlight();
    void applyLinePrefix(const QString& prefix, bool toggle = true);
    void applyNumberedList();
    void insertCodeBlock();
    void insertLink();
    void insertWikiLink();
    void insertImage(const QString& currentDocumentPath);
    void insertTable();
    void insertHorizontalRule();

signals:
    void imageInserted(const QString& alt);
    void undoAvailableChanged(bool available);
    void redoAvailableChanged(bool available);

private:
    void focusEditorAtEnd();

    QPlainTextEdit* m_editor = nullptr;
    QWidget* m_dialogParent = nullptr;
    bool m_canUndo = false;
    bool m_canRedo = false;
};
