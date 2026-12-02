#include "RelationshipGraphWebView.h"

#include <QCoreApplication>
#include <QDir>
#include <QHBoxLayout>
#include <QFile>
#include <QHideEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QShowEvent>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVariant>
#include <QVBoxLayout>
#include <QWebEnginePage>
#include <QWebEngineSettings>
#include <QWebEngineView>

#include <functional>
#include <utility>

namespace {

QString relationshipGraphResourceRoot()
{
    const QString overrideDirectory =
        qEnvironmentVariable(
            "NEBULA_RELATIONSHIP_GRAPH_RESOURCE_DIR").trimmed();
    if (!overrideDirectory.isEmpty()) {
        return QDir(overrideDirectory).absolutePath();
    }
    const QString applicationDirectory =
        QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(applicationDirectory).filePath(
            QStringLiteral("plugins/relationship_graph/resources")),
        QDir(applicationDirectory).filePath(
            QStringLiteral("../plugins/relationship_graph/resources"))
    };
    for (const QString& candidate : candidates) {
        if (QDir(candidate).exists()) {
            return QDir(candidate).absolutePath();
        }
    }
    return QString();
}

class RelationshipGraphPage final : public QWebEnginePage
{
public:
    RelationshipGraphPage(
        std::function<void(const QString&)> openNote,
        QObject* parent)
        : QWebEnginePage(parent)
        , m_openNote(std::move(openNote))
    {
    }

protected:
    bool acceptNavigationRequest(
        const QUrl& url,
        NavigationType type,
        bool) override
    {
        if (url.scheme()
            == QStringLiteral("nebula-graph-open")) {
            QString path = QUrl::fromPercentEncoding(
                url.path().toUtf8());
            while (path.startsWith(QLatin1Char('/'))) {
                path.remove(0, 1);
            }
            if (path.isEmpty()) {
                path = QUrl::fromPercentEncoding(
                    url.toString(QUrl::RemoveScheme
                                 | QUrl::RemoveAuthority)
                        .toUtf8());
            }
            if (!path.isEmpty() && m_openNote) {
                m_openNote(path);
            }
            return false;
        }
        return QWebEnginePage::acceptNavigationRequest(
            url, type, false);
    }

private:
    std::function<void(const QString&)> m_openNote;
};

QString safeJsonForScript(const QByteArray& json)
{
    QString value = QString::fromUtf8(json);
    value.replace(QLatin1Char('<'), QStringLiteral("\\u003c"));
    value.replace(QLatin1Char('>'), QStringLiteral("\\u003e"));
    value.replace(QChar::LineSeparator, QStringLiteral("\\u2028"));
    value.replace(QChar::ParagraphSeparator, QStringLiteral("\\u2029"));
    return value;
}

} // namespace

RelationshipGraphWebView::RelationshipGraphWebView(
    QWidget* parent)
    : Nebula::RelationshipGraph::ViewWidget(parent)
{
    setObjectName(QStringLiteral("RelationshipGraphWebView"));
    setAutoFillBackground(false);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* header = new QWidget(this);
    header->setObjectName(
        QStringLiteral("RelationshipGraphWebHeader"));
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(16, 8, 12, 8);
    headerLayout->setSpacing(12);
    auto* title = new QLabel(tr("关系图谱 · 炫酷预览"), header);
    title->setObjectName(
        QStringLiteral("RelationshipGraphWebTitle"));
    m_summary = new QLabel(header);
    m_summary->setObjectName(
        QStringLiteral("RelationshipGraphWebSummary"));
    m_backButton = new QToolButton(header);
    m_backButton->setObjectName(
        QStringLiteral("RelationshipGraphNative"));
    m_backButton->setText(tr("返回原生视图"));
    m_backButton->setToolTip(tr("返回可编辑的 Qt 关系图"));
    m_backButton->setAutoRaise(true);
    m_canvasButton = new QToolButton(header);
    m_canvasButton->setObjectName(
        QStringLiteral("RelationshipGraphCanvasMode"));
    m_canvasButton->setText(tr("炫彩图谱"));
    m_canvasButton->setToolTip(tr("切换到早期 WebEngine Canvas 图谱"));
    m_canvasButton->setAutoRaise(true);
    m_neuralButton = new QToolButton(header);
    m_neuralButton->setObjectName(
        QStringLiteral("RelationshipGraphNeuralMode"));
    m_neuralButton->setText(tr("神经网络"));
    m_neuralButton->setToolTip(tr("切换到完整 React 神经网络场景"));
    m_neuralButton->setAutoRaise(true);
    headerLayout->addWidget(title);
    headerLayout->addWidget(m_summary, 1);
    headerLayout->addWidget(m_canvasButton);
    headerLayout->addWidget(m_neuralButton);
    headerLayout->addWidget(m_backButton);
    layout->addWidget(header);

    m_web = new QWebEngineView(this);
    m_web->setObjectName(
        QStringLiteral("RelationshipGraphWebEngine"));
    m_web->setPage(new RelationshipGraphPage(
        [this](const QString& path) {
            emit noteActivated(path);
        },
        m_web));
    m_web->settings()->setAttribute(
        QWebEngineSettings::JavascriptEnabled, true);
    m_web->settings()->setAttribute(
        QWebEngineSettings::JavascriptCanOpenWindows, false);
    m_web->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessFileUrls, true);
    m_web->settings()->setAttribute(
        QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    layout->addWidget(m_web, 1);

    connect(m_backButton, &QToolButton::clicked,
            this, &RelationshipGraphWebView::nativeViewRequested);
    connect(m_canvasButton, &QToolButton::clicked,
            this, &RelationshipGraphWebView::canvasViewRequested);
    connect(m_neuralButton, &QToolButton::clicked,
            this, &RelationshipGraphWebView::neuralViewRequested);
    connect(m_web, &QWebEngineView::loadFinished,
            this, [this](bool ok) {
                m_pageLoaded = ok;
                m_applyAttempt = 0;
                if (ok) {
                    applyGraphData();
                }
            });
    const QString resourceRoot = relationshipGraphResourceRoot();
    QFile canvasFile(QDir(resourceRoot).filePath(
        QStringLiteral(
            "relationship-graph/relationship-graph.html")));
    if (canvasFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_canvasTemplate =
            QString::fromUtf8(canvasFile.readAll());
    }
}

void RelationshipGraphWebView::setViewMode(int mode)
{
    mode = qBound(1, mode, 2);
    if (m_viewMode == mode && m_pageLoaded) {
        return;
    }
    m_viewMode = mode;
    if (mode == 1) {
        loadCanvasPage();
    } else {
        loadNeuralPage();
    }
}

int RelationshipGraphWebView::viewMode() const
{
    return m_viewMode;
}

void RelationshipGraphWebView::render(
    const Nebula::RelationshipGraph::Snapshot& snapshot,
    const QString& currentPath,
    const QJsonObject& theme)
{
    QJsonArray nodes;
    for (const Nebula::RelationshipGraph::Node& node :
         snapshot.nodes) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), node.id);
        object.insert(QStringLiteral("title"), node.title);
        object.insert(QStringLiteral("path"), node.path);
        object.insert(QStringLiteral("depth"), node.depth);
        object.insert(QStringLiteral("degree"), node.degree);
        object.insert(QStringLiteral("current"), node.current);
        nodes.append(object);
    }
    QJsonArray edges;
    for (const Nebula::RelationshipGraph::Edge& edge :
         snapshot.edges) {
        QJsonObject object;
        object.insert(QStringLiteral("from"), edge.from);
        object.insert(QStringLiteral("to"), edge.to);
        edges.append(object);
    }
    QJsonObject payload;
    payload.insert(QStringLiteral("nodes"), nodes);
    payload.insert(QStringLiteral("edges"), edges);
    payload.insert(
        QStringLiteral("currentPath"), currentPath);
    payload.insert(
        QStringLiteral("scannedNotes"), snapshot.scannedNotes);
    const QByteArray json =
        QJsonDocument(payload).toJson(QJsonDocument::Compact);

    m_summary->setText(
        tr("已扫描 %1 个笔记 · 当前显示 %2 个节点、%3 条关系")
            .arg(snapshot.scannedNotes)
            .arg(snapshot.nodes.size())
            .arg(snapshot.edges.size()));
    m_pendingGraph = payload;
    m_pendingTheme = theme;
    if (!m_pageLoaded && isVisible()) {
        if (m_viewMode == 1) {
            loadCanvasPage();
        } else {
            loadNeuralPage();
        }
        return;
    }
    if (m_viewMode == 1) {
        loadCanvasPage();
    } else {
        applyGraphData();
    }
}

void RelationshipGraphWebView::applyGraphData()
{
    if (m_viewMode != 2
        || !m_pageLoaded || !m_web
        || m_pendingGraph.isEmpty()) {
        return;
    }
    const QString graphJson = safeJsonForScript(
        QJsonDocument(m_pendingGraph).toJson(
            QJsonDocument::Compact));
    const QString themeJson = safeJsonForScript(
        QJsonDocument(m_pendingTheme).toJson(
            QJsonDocument::Compact));
    const QString script = QStringLiteral(
        "(()=>{"
        "if(!window.NebulaGraph)return false;"
        "window.NebulaGraph.setData(%1,%2);"
        "return true;"
        "})();")
        .arg(graphJson, themeJson);
    m_web->page()->runJavaScript(
        script, [this](const QVariant& result) {
            if (!result.toBool() && m_applyAttempt++ < 100) {
                QTimer::singleShot(
                    100, this,
                    &RelationshipGraphWebView::applyGraphData);
            }
        });
}

void RelationshipGraphWebView::loadCanvasPage()
{
    m_pageLoaded = false;
    m_applyAttempt = 0;
    if (!m_web || m_canvasTemplate.isEmpty()
        || m_pendingGraph.isEmpty()) {
        return;
    }
    QString document = m_canvasTemplate;
    document.replace(
        QStringLiteral("__NEBULA_GRAPH_DATA__"),
        safeJsonForScript(
            QJsonDocument(m_pendingGraph).toJson(
                QJsonDocument::Compact)));
    document.replace(
        QStringLiteral("__NEBULA_GRAPH_THEME__"),
        safeJsonForScript(
            QJsonDocument(m_pendingTheme).toJson(
                QJsonDocument::Compact)));
    m_web->setHtml(
        document,
        QUrl::fromLocalFile(QDir(
            relationshipGraphResourceRoot()).filePath(
                QStringLiteral("relationship-graph/"))));
}

void RelationshipGraphWebView::loadNeuralPage()
{
    m_pageLoaded = false;
    m_applyAttempt = 0;
    if (m_web) {
        m_web->setUrl(QUrl::fromLocalFile(QDir(
            relationshipGraphResourceRoot()).filePath(
                QStringLiteral("neural-dashboard/index.html"))));
    }
}

void RelationshipGraphWebView::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    setAttribute(Qt::WA_DontShowOnScreen, false);
    if (!m_pageLoaded) {
        if (m_viewMode == 1) {
            loadCanvasPage();
        } else {
            loadNeuralPage();
        }
    }
    QTimer::singleShot(0, this, [this] {
        if (!m_web) {
            return;
        }
        m_web->show();
        m_web->page()->runJavaScript(
            QStringLiteral(
                "window.dispatchEvent(new Event('resize'));"));
    });
}

void RelationshipGraphWebView::hideEvent(QHideEvent* event)
{
    setAttribute(Qt::WA_DontShowOnScreen, true);
    if (m_web) {
        m_web->hide();
    }
    QWidget::hideEvent(event);
}
