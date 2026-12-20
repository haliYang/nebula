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
#include <QVector>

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

struct HighlightRange {
    int openingStart = 0;
    int openingEnd = 0;
    int closingStart = 0;
    int closingEnd = 0;
};

QVector<HighlightRange> highlightRanges(const QString& source)
{
    QVector<HighlightRange> ranges;
    static const QRegularExpression equalsHighlight(
        QStringLiteral("==([^\\n]+?)=="));
    auto equalsMatches = equalsHighlight.globalMatch(source);
    while (equalsMatches.hasNext()) {
        const QRegularExpressionMatch match = equalsMatches.next();
        const QString body = match.captured(1);
        if (body.isEmpty()
            || body.front().isSpace()
            || body.back().isSpace()) {
            continue;
        }
        HighlightRange range;
        range.openingStart = match.capturedStart();
        range.openingEnd = match.capturedStart() + 2;
        range.closingStart = match.capturedEnd() - 2;
        range.closingEnd = match.capturedEnd();
        ranges.append(range);
    }
    return ranges;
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
    connect(m_editor, &QPlainTextEdit::undoAvailable, this,
            [this](bool available) {
                if (m_canUndo == available) {
                    return;
                }
                m_canUndo = available;
                emit undoAvailableChanged(available);
            });
    connect(m_editor, &QPlainTextEdit::redoAvailable, this,
            [this](bool available) {
                if (m_canRedo == available) {
                    return;
                }
                m_canRedo = available;
                emit redoAvailableChanged(available);
            });
    refreshHistoryState();
}
void MarkdownEditorCommands::wrapSelection(const QString& before,
                                         const QString& after,
                                         const QString& placeholder)
{
    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText();
    selected.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    const int selectionStart = cursor.selectionStart();
    const int selectionEnd = cursor.selectionEnd();
    const QString document = m_editor->toPlainText();
    const bool wrappedOutside =
        selectionStart >= before.size()
        && selectionEnd + after.size() <= document.size()
        && document.mid(
               selectionStart - before.size(),
               before.size()) == before
        && document.mid(
               selectionEnd, after.size()) == after;
    const bool wrappedInside =
        selected.startsWith(before)
        && selected.endsWith(after)
        && selected.size() >= before.size() + after.size();
    if (wrappedOutside || wrappedInside) {
        const int removalStart = wrappedOutside
            ? selectionStart - before.size() : selectionStart;
        const int removalEnd = wrappedOutside
            ? selectionEnd + after.size() : selectionEnd;
        const QString body = wrappedOutside
            ? selected
            : selected.mid(
                  before.size(),
                  selected.size() - before.size() - after.size());
        QTextCursor edit(m_editor->document());
        edit.setPosition(removalStart);
        edit.setPosition(removalEnd, QTextCursor::KeepAnchor);
        edit.beginEditBlock();
        edit.insertText(body);
        edit.endEditBlock();
        QTextCursor restored(m_editor->document());
        restored.setPosition(removalStart);
        restored.setPosition(
            removalStart + body.size(),
            QTextCursor::KeepAnchor);
        m_editor->setTextCursor(restored);
        m_editor->setFocus();
        return;
    }
    if (selected.isEmpty()) {
        selected = placeholder;
    }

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

void MarkdownEditorCommands::undo()
{
    if (!m_editor) {
        return;
    }
    m_editor->undo();
    refreshHistoryState();
    m_editor->setFocus();
}

void MarkdownEditorCommands::redo()
{
    if (!m_editor) {
        return;
    }
    m_editor->redo();
    refreshHistoryState();
    m_editor->setFocus();
}

bool MarkdownEditorCommands::canUndo() const
{
    return m_canUndo;
}

bool MarkdownEditorCommands::canRedo() const
{
    return m_canRedo;
}

void MarkdownEditorCommands::applyHighlight()
{
    QTextCursor cursor = m_editor->textCursor();
    QTextDocument* document = m_editor->document();
    const QString source = document->toPlainText();
    const QVector<HighlightRange> ranges =
        highlightRanges(source);
    const bool hasSelection = cursor.hasSelection();
    const int selectionStart = cursor.selectionStart();
    const int selectionEnd = cursor.selectionEnd();
    const int cursorPosition = cursor.position();

    const HighlightRange* target = nullptr;
    bool selectedWholeHighlight = false;
    for (const HighlightRange& range : ranges) {
        const bool whole =
            hasSelection
            && selectionStart == range.openingStart
            && selectionEnd == range.closingEnd;
        const bool inside =
            hasSelection
                ? selectionStart >= range.openingEnd
                    && selectionEnd <= range.closingStart
                : cursorPosition >= range.openingEnd
                    && cursorPosition <= range.closingStart;
        if (whole || inside) {
            target = &range;
            selectedWholeHighlight = whole;
            break;
        }
    }

    if (!target) {
        wrapSelection(QStringLiteral("=="), QStringLiteral("=="),
                      tr("高亮文字"));
        return;
    }

    const int oldOpeningLength =
        target->openingEnd - target->openingStart;
    int restoredStart = selectionStart;
    int restoredEnd = selectionEnd;
    int restoredPosition = cursorPosition;

    QTextCursor edit(document);
    edit.beginEditBlock();
    edit.setPosition(target->closingStart);
    edit.setPosition(
        target->closingEnd, QTextCursor::KeepAnchor);
    edit.removeSelectedText();
    edit.setPosition(target->openingStart);
    edit.setPosition(
        target->openingEnd, QTextCursor::KeepAnchor);
    edit.removeSelectedText();
    edit.endEditBlock();

    if (hasSelection) {
        if (selectedWholeHighlight) {
            restoredStart = target->openingStart;
            restoredEnd =
                target->openingStart
                + target->closingStart
                - target->openingEnd;
        } else {
            restoredStart =
                selectionStart - oldOpeningLength;
            restoredEnd =
                selectionEnd - oldOpeningLength;
        }
    } else {
        restoredPosition = qMax(
            target->openingStart,
            cursorPosition - oldOpeningLength);
    }

    QTextCursor restored(document);
    restored.setPosition(
        hasSelection ? restoredStart : restoredPosition);
    if (hasSelection) {
        restored.setPosition(
            restoredEnd, QTextCursor::KeepAnchor);
    }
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

void MarkdownEditorCommands::refreshHistoryState()
{
    const bool canUndo =
        m_editor && m_editor->document()->isUndoAvailable();
    const bool canRedo =
        m_editor && m_editor->document()->isRedoAvailable();
    if (m_canUndo != canUndo) {
        m_canUndo = canUndo;
        emit undoAvailableChanged(canUndo);
    }
    if (m_canRedo != canRedo) {
        m_canRedo = canRedo;
        emit redoAvailableChanged(canRedo);
    }
}
