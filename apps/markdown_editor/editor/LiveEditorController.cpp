#include "LiveEditorController.h"

#include "../app/StartupTrace.h"
#include "../webengine_suite/WebEngineSuiteLoader.h"
#ifdef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
#include "WebEngineMarkdownEditor.h"
#endif

LiveEditorController::LiveEditorController(
    QWidget* viewParent,
    QObject* parent)
    : QObject(parent)
{
#ifdef NEBULA_MARKDOWN_EDITOR_LITE_PREVIEW
    m_backend = new WebEngineMarkdownEditor(viewParent, this);
#else
    m_backend =
        Nebula::WebEngineSuite::webEngineSuiteLoader().createLiveEditor(
            viewParent, this);
#endif
    StartupTrace::mark(
        m_backend
            ? QStringLiteral("live_editor.created")
            : QStringLiteral("live_editor.unavailable"));
    connectBackendSignals();
}

void LiveEditorController::connectBackendSignals()
{
    if (!m_backend) {
        return;
    }
    QObject* backendObject = m_backend->object();
    connect(
        backendObject, SIGNAL(ready()),
        this, SIGNAL(ready()));
    connect(
        backendObject, SIGNAL(textChanged(QString,QString)),
        this, SIGNAL(textChanged(QString,QString)));
    connect(
        backendObject, SIGNAL(cursorMoved(int,int)),
        this, SIGNAL(cursorMoved(int,int)));
    connect(
        backendObject, SIGNAL(selectionChanged(int,int,int,int)),
        this, SIGNAL(selectionChanged(int,int,int,int)));
    connect(
        backendObject, SIGNAL(historyChanged(bool,bool)),
        this, SIGNAL(historyChanged(bool,bool)));
    connect(
        backendObject,
        SIGNAL(hostCommandRequested(QString,QVariant)),
        this,
        SIGNAL(hostCommandRequested(QString,QVariant)));
    connect(
        backendObject, SIGNAL(imagePasted(QString,QString)),
        this, SIGNAL(imagePasted(QString,QString)));
    connect(
        backendObject, SIGNAL(wikiLinkActivated(QString)),
        this, SIGNAL(wikiLinkActivated(QString)));
    connect(
        backendObject, SIGNAL(documentLinkActivated(QString)),
        this, SIGNAL(documentLinkActivated(QString)));
}

QWidget* LiveEditorController::widget() const
{
    return m_backend ? m_backend->widget() : nullptr;
}

bool LiveEditorController::isReady() const
{
    return m_backend && m_backend->isReady();
}

void LiveEditorController::setDocument(
    const QString& stateId,
    const QString& text,
    const QUrl& baseUrl,
    const QJsonObject& theme)
{
    if (m_backend) {
        m_backend->setDocument(stateId, text, baseUrl, theme);
    }
}

void LiveEditorController::setTheme(const QJsonObject& theme)
{
    if (m_backend) {
        m_backend->setTheme(theme);
    }
}

void LiveEditorController::focus()
{
    if (m_backend) {
        m_backend->focus();
    }
}

void LiveEditorController::scrollToSourceLine(
    int line, int lineCount)
{
    if (m_backend) {
        m_backend->scrollToSourceLine(line, lineCount);
    }
}

void LiveEditorController::applyCommand(
    const QString& command, const QVariant& argument)
{
    if (m_backend) {
        m_backend->applyCommand(command, argument);
    }
}

void LiveEditorController::flush()
{
    if (m_backend) {
        m_backend->flush();
    }
}

void LiveEditorController::removeState(const QString& stateId)
{
    if (m_backend) {
        m_backend->removeState(stateId);
    }
}
