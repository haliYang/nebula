#include "WebEngineMarkdownEditor.h"
#include "../ui/ContentZoom.h"

#include "LivePreviewBridge.h"

#include <QDebug>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QWebChannel>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>

namespace {
class LiveEditorWebPage final : public QWebEnginePage
{
public:
    using QWebEnginePage::QWebEnginePage;

protected:
    void javaScriptConsoleMessage(
        JavaScriptConsoleMessageLevel level,
        const QString& message,
        int lineNumber,
        const QString& sourceId) override
    {
        Q_UNUSED(level)
        qWarning().noquote()
            << "CodeMirror:" << sourceId
            << lineNumber << message;
    }
};

QString livePreviewHtml()
{
    QFile file(QStringLiteral(
        ":/webvendor/codemirror/live-preview.html"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

QUrl defaultBaseUrl()
{
    return QUrl(QStringLiteral(
        "qrc:/webvendor/codemirror/"));
}
}

WebEngineMarkdownEditor::WebEngineMarkdownEditor(
    QWidget* viewParent, QObject* parent)
    : QObject(parent)
    , m_view(new QWebEngineView(viewParent))
    , m_bridge(new LivePreviewBridge(this))
{
    m_view->setObjectName(
        QStringLiteral("WebEngineMarkdownEditor"));
    m_view->setPage(new LiveEditorWebPage(m_view));
    m_view->setZoomFactor(
        ContentZoom::kDefaultFactor);
    m_view->setAttribute(Qt::WA_TranslucentBackground);
    m_view->page()->setBackgroundColor(Qt::transparent);
    m_view->settings()->setAttribute(
        QWebEngineSettings::JavascriptEnabled, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    m_view->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::JavascriptCanOpenWindows, false);
    m_view->settings()->setAttribute(
        QWebEngineSettings::PluginsEnabled, false);

    auto* channel = new QWebChannel(m_view->page());
    channel->registerObject(
        QStringLiteral("nebulaLiveEditor"), m_bridge);
    m_view->page()->setWebChannel(channel);

    connect(m_bridge, &LivePreviewBridge::textChanged,
            this, &WebEngineMarkdownEditor::textChanged);
    connect(m_bridge, &LivePreviewBridge::cursorMoved,
            this, &WebEngineMarkdownEditor::cursorMoved);
    connect(m_bridge, &LivePreviewBridge::selectionChanged,
            this, &WebEngineMarkdownEditor::selectionChanged);
    connect(m_bridge, &LivePreviewBridge::historyChanged,
            this, &WebEngineMarkdownEditor::historyChanged);
    connect(
        m_bridge, &LivePreviewBridge::hostCommandRequested,
        this, &WebEngineMarkdownEditor::hostCommandRequested);
    connect(m_bridge, &LivePreviewBridge::imagePasted,
            this, &WebEngineMarkdownEditor::imagePasted);
    connect(m_bridge, &LivePreviewBridge::wikiLinkActivated,
            this, &WebEngineMarkdownEditor::wikiLinkActivated);
    connect(m_bridge, &LivePreviewBridge::documentLinkActivated,
            this, &WebEngineMarkdownEditor::documentLinkActivated);
    connect(m_bridge, &LivePreviewBridge::ready,
            this, [this] {
                m_editorReady = true;
                sendDocument();
                emit ready();
            });
    connect(m_view, &QWebEngineView::loadFinished,
            this, [this](bool ok) {
                m_pageLoaded = ok;
                if (ok) {
                    syncFixedScrollbarMetrics();
                }
                if (ok && m_editorReady) {
                    sendDocument();
                }
            });

    m_view->setHtml(livePreviewHtml(), defaultBaseUrl());
}

QObject* WebEngineMarkdownEditor::object()
{
    return this;
}

QWidget* WebEngineMarkdownEditor::widget() const
{
    return m_view;
}

QWebEngineView* WebEngineMarkdownEditor::view() const
{
    return m_view;
}

bool WebEngineMarkdownEditor::isReady() const
{
    return m_pageLoaded && m_editorReady;
}

void WebEngineMarkdownEditor::setDocument(
    const QString& stateId,
    const QString& text,
    const QUrl& baseUrl,
    const QJsonObject& theme)
{
    m_pendingStateId = stateId;
    m_pendingText = text;
    m_pendingBaseUrl =
        baseUrl.isValid() ? baseUrl : defaultBaseUrl();
    m_theme = theme;
    sendDocument();
}

void WebEngineMarkdownEditor::setTheme(
    const QJsonObject& theme)
{
    m_theme = theme;
    if (isReady()) {
        runEditorCall(
            QStringLiteral("setTheme"),
            QJsonArray{theme});
        const QString imageSource = theme.value(
            QStringLiteral("backgroundImage")).toString();
        const QString backgroundBase = theme.value(
            QStringLiteral("backgroundBase")).toString();
        const QString scrollbar = theme.value(
            QStringLiteral("scrollbar")).toString();
        const QString scrollbarHover = theme.value(
            QStringLiteral("scrollbarHover")).toString();
        const qreal imageOpacity = qBound(
            0.0,
            theme.value(
                QStringLiteral("backgroundImageOpacity"))
                .toDouble(1.0),
            1.0);
        const QString scriptValue = QString::fromUtf8(
            QJsonDocument(QJsonArray{
                              imageSource, backgroundBase,
                              scrollbar, scrollbarHover})
                .toJson(
                QJsonDocument::Compact));
        m_view->page()->runJavaScript(
            QStringLiteral(
                "(()=>{const source=(%1)[0],base=(%1)[1],"
                "scrollbar=(%1)[2],scrollbarHover=(%1)[3];"
                "const opacity=%2;"
                "const image=document.getElementById("
                "'theme-background');"
                "const tint=document.getElementById("
                "'theme-background-tint');"
                "if(base){document.body.style.backgroundColor=base;}"
                "document.documentElement.style.setProperty("
                "'--lp-scrollbar',scrollbar||'#344052');"
                "document.documentElement.style.setProperty("
                "'--lp-scrollbar-hover',"
                "scrollbarHover||'#84b4ff');"
                "if(image){image.src=source||'';"
                "image.style.opacity=opacity;"
                "image.style.display=source?'block':'none';}"
                "if(tint){tint.style.display='block';}"
                "})();")
                .arg(scriptValue,
                     QString::number(imageOpacity, 'f', 3)));
    }
}

void WebEngineMarkdownEditor::focus()
{
    if (!isReady()) {
        return;
    }
    m_view->setFocus();
    QTimer::singleShot(0, this, [this] {
        runEditorCall(
            QStringLiteral("focus"), QJsonArray());
    });
}

void WebEngineMarkdownEditor::scrollToSourceLine(
    int line, int lineCount)
{
    Q_UNUSED(lineCount);
    if (!isReady() || line <= 0) {
        return;
    }
    runEditorCall(
        QStringLiteral("scrollToLine"),
        QJsonArray{line});
    focus();
}

void WebEngineMarkdownEditor::applyCommand(
    const QString& command, const QVariant& argument)
{
    if (!isReady() || command.isEmpty()) {
        return;
    }
    runEditorCall(
        QStringLiteral("applyCommand"),
        QJsonArray{
            command,
            QJsonValue::fromVariant(argument)});
    focus();
}

void WebEngineMarkdownEditor::flush()
{
    if (isReady()) {
        runEditorCall(QStringLiteral("flush"), QJsonArray());
    }
}

void WebEngineMarkdownEditor::removeState(const QString& stateId)
{
    if (!isReady() || stateId.isEmpty()) {
        return;
    }
    runEditorCall(
        QStringLiteral("removeState"),
        QJsonArray{stateId});
}

void WebEngineMarkdownEditor::sendDocument()
{
    if (!isReady()) {
        return;
    }
    runEditorCall(
        QStringLiteral("setTheme"),
        QJsonArray{m_theme});
    runEditorCall(
        QStringLiteral("setContent"),
        QJsonArray{
            m_pendingStateId,
            m_pendingText,
            m_pendingBaseUrl.toString()});
}

void WebEngineMarkdownEditor::syncFixedScrollbarMetrics()
{
    if (!m_view || !m_view->page()) {
        return;
    }
    m_view->page()->runJavaScript(
        ContentZoom::fixedWebScrollbarScript(
            m_view->zoomFactor()));
}

void WebEngineMarkdownEditor::runEditorCall(
    const QString& function,
    const QJsonArray& arguments)
{
    const QString values = QString::fromUtf8(
        QJsonDocument(arguments).toJson(QJsonDocument::Compact));
    m_view->page()->runJavaScript(
        QStringLiteral(
            "(function(){"
            "if(!window.NebulaCodeMirror)return false;"
            "window.NebulaCodeMirror.%1.apply("
            "window.NebulaCodeMirror,%2);"
            "return true;"
            "})();")
            .arg(function, values));
}
