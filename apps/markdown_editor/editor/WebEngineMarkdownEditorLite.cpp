#include "WebEngineMarkdownEditor.h"

#include <QPlainTextEdit>
#include <QTextBlock>
#include <QTextCursor>
#include <QTimer>

WebEngineMarkdownEditor::WebEngineMarkdownEditor(
    QWidget* viewParent,
    QObject* parent)
    : QObject(parent)
    , m_liteEditor(new QPlainTextEdit(viewParent))
{
    m_liteEditor->setObjectName(
        QStringLiteral("LiteLivePreviewEditor"));
    m_liteEditor->setReadOnly(true);
}

QObject* WebEngineMarkdownEditor::object()
{
    return this;
}

QWidget* WebEngineMarkdownEditor::widget() const
{
    return m_liteEditor;
}

QWebEngineView* WebEngineMarkdownEditor::view() const
{
    return nullptr;
}

bool WebEngineMarkdownEditor::isReady() const
{
    return false;
}

void WebEngineMarkdownEditor::setDocument(
    const QString& stateId,
    const QString& text,
    const QUrl&,
    const QJsonObject&)
{
    m_pendingStateId = stateId;
    m_pendingText = text;
    m_liteEditor->setPlainText(text);
}

void WebEngineMarkdownEditor::setTheme(const QJsonObject& theme)
{
    m_theme = theme;
}

void WebEngineMarkdownEditor::focus()
{
    m_liteEditor->setFocus();
}

void WebEngineMarkdownEditor::scrollToSourceLine(
    int line, int)
{
    const QTextBlock block =
        m_liteEditor->document()->findBlockByNumber(line - 1);
    if (block.isValid()) {
        QTextCursor cursor(block);
        cursor.movePosition(QTextCursor::StartOfBlock);
        m_liteEditor->setTextCursor(cursor);
        m_liteEditor->centerCursor();
    }
}

void WebEngineMarkdownEditor::applyCommand(
    const QString&, const QVariant&)
{
}

void WebEngineMarkdownEditor::flush()
{
}

void WebEngineMarkdownEditor::removeState(const QString&)
{
}

void WebEngineMarkdownEditor::sendDocument()
{
}

void WebEngineMarkdownEditor::runEditorCall(
    const QString&, const QJsonArray&)
{
}
