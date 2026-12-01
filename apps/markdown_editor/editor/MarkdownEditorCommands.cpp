#include "MarkdownEditorCommands.h"

#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>

namespace {
QString stripLineMarker(QString text)
{
    static const QRegularExpression marker(
        QStringLiteral(
            "^\\s{0,3}(?:#{1,6}\\s+"
            "|>\\s?"
            "|[-*+]\\s+(?:\\[[ xX]\\]\\s+)?"
            "|\\d+\\.\\s+)"));
    text.remove(marker);
    return text;
}

bool selectionEndsAtBlockStart(const QTextCursor& cursor)
{
    return cursor.hasSelection()
        && cursor.selectionEnd() > cursor.selectionStart()
        && cursor.document()->findBlock(cursor.selectionEnd()).position()
            == cursor.selectionEnd();
}
}

MarkdownEditorCommands::MarkdownEditorCommands(
    QPlainTextEdit* editor,
    QWidget* dialogParent,
    QObject* parent)
    : QObject(parent)
    , m_editor(editor)
    , m_dialogParent(dialogParent)
{
}
void MarkdownEditorCommands::wrapSelection(const QString& before,
                                         const QString& after,
                                         const QString& placeholder)
{
    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText();
    selected.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    if (selected.isEmpty()) {
        selected = placeholder;
    }

    const int selectionStart = cursor.selectionStart();
    cursor.beginEditBlock();
    cursor.insertText(before + selected + after);
    cursor.endEditBlock();

    QTextCursor restored = m_editor->textCursor();
    restored.setPosition(selectionStart + before.size());
    restored.setPosition(selectionStart + before.size() + selected.size(),
                         QTextCursor::KeepAnchor);
    m_editor->setTextCursor(restored);
    m_editor->setFocus();
}

void MarkdownEditorCommands::applyLinePrefix(const QString& prefix, bool toggle)
{
    QTextCursor cursor = m_editor->textCursor();
    QTextDocument* document = m_editor->document();
    const int firstBlock =
        document->findBlock(cursor.selectionStart()).blockNumber();
    int lastBlock = document->findBlock(cursor.selectionEnd()).blockNumber();
    if (selectionEndsAtBlockStart(cursor) && lastBlock > firstBlock) {
        --lastBlock;
    }

    QTextCursor edit(document);
    edit.beginEditBlock();
    for (int blockNumber = firstBlock;
         blockNumber <= lastBlock;
         ++blockNumber) {
        QTextBlock block = document->findBlockByNumber(blockNumber);
        if (!block.isValid()) {
            continue;
        }
        QTextCursor line(block);
        line.movePosition(QTextCursor::StartOfBlock);
        line.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        const QString original = line.selectedText();
        const bool alreadyApplied =
            toggle && original.startsWith(prefix);
        line.insertText(alreadyApplied
                            ? stripLineMarker(original)
                            : prefix + stripLineMarker(original));
    }
    edit.endEditBlock();

    QTextCursor restored(document);
    const QTextBlock first = document->findBlockByNumber(firstBlock);
    const QTextBlock last = document->findBlockByNumber(lastBlock);
    restored.setPosition(first.position());
    restored.setPosition(last.position() + qMax(0, last.length() - 1),
                         QTextCursor::KeepAnchor);
    m_editor->setTextCursor(restored);
    m_editor->setFocus();
}

void MarkdownEditorCommands::applyNumberedList()
{
    QTextCursor cursor = m_editor->textCursor();
    QTextDocument* document = m_editor->document();
    const int firstBlock =
        document->findBlock(cursor.selectionStart()).blockNumber();
    int lastBlock = document->findBlock(cursor.selectionEnd()).blockNumber();
    if (selectionEndsAtBlockStart(cursor) && lastBlock > firstBlock) {
        --lastBlock;
    }

    QTextCursor edit(document);
    edit.beginEditBlock();
    int itemNumber = 1;
    for (int blockNumber = firstBlock;
         blockNumber <= lastBlock;
         ++blockNumber) {
        QTextBlock block = document->findBlockByNumber(blockNumber);
        if (!block.isValid()) {
            continue;
        }
        QTextCursor line(block);
        line.movePosition(QTextCursor::StartOfBlock);
        line.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        line.insertText(
            QStringLiteral("%1. %2")
                .arg(itemNumber++)
                .arg(stripLineMarker(line.selectedText())));
    }
    edit.endEditBlock();
    focusEditorAtEnd();
}

void MarkdownEditorCommands::insertCodeBlock()
{
    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText();
    selected.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));

    if (selected.isEmpty()) {
        cursor.beginEditBlock();
        cursor.insertText(QStringLiteral("```cpp\n\n```"));
        cursor.endEditBlock();
        cursor.movePosition(QTextCursor::Up);
        cursor.movePosition(QTextCursor::EndOfBlock);
        m_editor->setTextCursor(cursor);
    } else {
        const int selectionStart = cursor.selectionStart();
        cursor.beginEditBlock();
        cursor.insertText(QStringLiteral("```\n") + selected
                          + QStringLiteral("\n```"));
        cursor.endEditBlock();
        QTextCursor restored = m_editor->textCursor();
        restored.setPosition(selectionStart + 4);
        restored.setPosition(selectionStart + 4 + selected.size(),
                             QTextCursor::KeepAnchor);
        m_editor->setTextCursor(restored);
    }
    m_editor->setFocus();
}

void MarkdownEditorCommands::insertLink()
{
    bool accepted = false;
    const QString url = QInputDialog::getText(
        m_dialogParent,
        tr("插入链接"),
        tr("链接地址："),
        QLineEdit::Normal,
        QStringLiteral("https://"),
        &accepted);
    if (!accepted || url.trimmed().isEmpty()) {
        return;
    }

    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText();
    selected.replace(QChar::ParagraphSeparator, QLatin1Char(' '));
    if (selected.isEmpty()) {
        selected = tr("链接文字");
    }
    wrapSelection(QStringLiteral("["),
                  QStringLiteral("](%1)").arg(url.trimmed()),
                  selected);
}

void MarkdownEditorCommands::insertWikiLink()
{
    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText();
    selected.replace(QChar::ParagraphSeparator, QLatin1Char(' '));

    bool accepted = false;
    const QString target = QInputDialog::getText(
        m_dialogParent,
        tr("插入双链"),
        tr("知识库笔记名称（可包含 #标题，使用 | 设置显示名）："),
        QLineEdit::Normal,
        selected.trimmed(),
        &accepted).trimmed();
    if (!accepted || target.isEmpty()) {
        return;
    }

    QString body = target;
    if (!selected.trimmed().isEmpty()
        && selected.trimmed() != target
        && !target.contains(QLatin1Char('|'))) {
        body += QLatin1Char('|') + selected.trimmed();
    }
    const int selectionStart = cursor.selectionStart();
    cursor.beginEditBlock();
    cursor.insertText(QStringLiteral("[[") + body + QStringLiteral("]]"));
    cursor.endEditBlock();

    QTextCursor restored(m_editor->document());
    restored.setPosition(selectionStart + 2);
    restored.setPosition(
        selectionStart + 2 + target.size(),
        QTextCursor::KeepAnchor);
    m_editor->setTextCursor(restored);
    m_editor->setFocus();
}

void MarkdownEditorCommands::insertImage(const QString& currentDocumentPath)
{
    const QString startDirectory = currentDocumentPath.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
        : QFileInfo(currentDocumentPath).absolutePath();
    const QString imagePath = QFileDialog::getOpenFileName(
        m_dialogParent,
        tr("插入本地图片"),
        startDirectory,
        tr("图片文件 (*.png *.jpg *.jpeg *.gif *.bmp *.webp *.svg);;所有文件 (*)"));
    if (imagePath.isEmpty()) {
        return;
    }

    QString alt = QFileInfo(imagePath).completeBaseName();
    alt.replace(QLatin1Char('['), QStringLiteral("\\["));
    alt.replace(QLatin1Char(']'), QStringLiteral("\\]"));

    QString source;
    if (currentDocumentPath.isEmpty()) {
        source = QUrl::fromLocalFile(QFileInfo(imagePath).absoluteFilePath())
                     .toString(QUrl::FullyEncoded);
    } else {
        source = QDir(QFileInfo(currentDocumentPath).absolutePath())
                     .relativeFilePath(QFileInfo(imagePath).absoluteFilePath());
        source = QDir::fromNativeSeparators(source);
    }
    if (source.contains(QLatin1Char(' '))
        || source.contains(QLatin1Char('('))
        || source.contains(QLatin1Char(')'))) {
        source = QLatin1Char('<') + source + QLatin1Char('>');
    }

    QTextCursor cursor = m_editor->textCursor();
    const QString prefix = cursor.block().text().trimmed().isEmpty()
        ? QString() : QStringLiteral("\n\n");
    cursor.insertText(
        prefix + QStringLiteral("![%1](%2)").arg(alt, source)
        + QStringLiteral("\n\n"));
    m_editor->setTextCursor(cursor);
    m_editor->setFocus();
    emit imageInserted(alt);
}

void MarkdownEditorCommands::insertTable()
{
    const QString table = QStringLiteral(
        "\n\n| 列 1 | 列 2 | 列 3 |\n"
        "| --- | --- | --- |\n"
        "| 内容 | 内容 | 内容 |\n"
        "| 内容 | 内容 | 内容 |\n\n");
    m_editor->textCursor().insertText(table);
    focusEditorAtEnd();
}

void MarkdownEditorCommands::insertHorizontalRule()
{
    m_editor->textCursor().insertText(QStringLiteral("\n\n---\n\n"));
    focusEditorAtEnd();
}

void MarkdownEditorCommands::focusEditorAtEnd()
{
    m_editor->setFocus();
}
