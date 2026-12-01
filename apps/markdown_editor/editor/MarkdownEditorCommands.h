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

private:
    void focusEditorAtEnd();

    QPlainTextEdit* m_editor = nullptr;
    QWidget* m_dialogParent = nullptr;
};
