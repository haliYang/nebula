#include "RelationshipGraphPageController.h"

#include <nebula/relationship_graph/RelationshipGraphViewPlugin.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QJsonObject>
#include <QtConcurrent>
#include <QWidget>

namespace {
QColor themeColor(const QString& token, const char* fallback)
{
    return DesignThemeManager::instance()->color(
        token, QColor(QString::fromLatin1(fallback)));
}

bool sameRoots(
    const QStringList& left,
    const QStringList& right)
{
    if (left.size() != right.size()) {
        return false;
    }
    for (int index = 0; index < left.size(); ++index) {
        if (left.at(index) != right.at(index)) {
            return false;
        }
    }
    return true;
}

bool sameSnapshot(
    const Nebula::RelationshipGraph::Snapshot& left,
    const Nebula::RelationshipGraph::Snapshot& right)
{
    if (left.centerId != right.centerId
        || left.scannedNotes != right.scannedNotes
        || left.nodes.size() != right.nodes.size()
        || left.edges.size() != right.edges.size()) {
        return false;
    }
    for (int index = 0; index < left.nodes.size(); ++index) {
        const auto& a = left.nodes.at(index);
        const auto& b = right.nodes.at(index);
        if (a.id != b.id || a.title != b.title
            || a.path != b.path || a.depth != b.depth
            || a.degree != b.degree
            || a.current != b.current) {
            return false;
        }
    }
    for (int index = 0; index < left.edges.size(); ++index) {
        const auto& a = left.edges.at(index);
        const auto& b = right.edges.at(index);
        if (a.from != b.from || a.to != b.to) {
            return false;
        }
    }
    return true;
}
} // namespace

RelationshipGraphPageController::RelationshipGraphPageController(
    QWidget* viewParent,
    QObject* parent)
    : QObject(parent)
    , m_viewParent(viewParent)
    , m_nativeView(
          new Nebula::RelationshipGraph::GraphWidget(viewParent))
{
    m_nativeView->hide();
    connect(
        m_nativeView,
        &Nebula::RelationshipGraph::GraphWidget::noteActivated,
        this, &RelationshipGraphPageController::noteActivated);
    connect(
        m_nativeView,
        &Nebula::RelationshipGraph::GraphWidget::webPreviewRequested,
        this, [this] { setViewMode(1); });
    connect(
        m_nativeView,
        &Nebula::RelationshipGraph::GraphWidget::refreshRequested,
        this, [this](const QString& currentPath) {
            refresh(
                m_rootPaths,
                currentPath.isEmpty()
                    ? m_currentPath : currentPath,
                m_darkTheme,
                true);
        });
}

RelationshipGraphPageController::~RelationshipGraphPageController()
{
    if (m_cancelToken) {
        m_cancelToken->store(true, std::memory_order_release);
    }
}

Nebula::RelationshipGraph::GraphWidget*
RelationshipGraphPageController::nativeView() const
{
    return m_nativeView;
}

Nebula::RelationshipGraph::ViewWidget*
RelationshipGraphPageController::webView() const
{
    return m_webView;
}

const Nebula::RelationshipGraph::Snapshot&
RelationshipGraphPageController::snapshot() const
{
    return m_snapshot;
}

void RelationshipGraphPageController::refresh(
    const QStringList& rootPaths,
    const QString& currentPath,
    bool darkTheme,
    bool forceRefresh)
{
    m_rootPaths = rootPaths;
    m_currentPath = currentPath;
    m_darkTheme = darkTheme;
    m_theme = themeJson(darkTheme);

    const bool cacheMatches =
        m_hasSnapshot
        && sameRoots(m_snapshotRootPaths, rootPaths)
        && m_snapshotCurrentPath == currentPath;
    const bool sameRequestInFlight =
        m_refreshInFlight
        && sameRoots(m_requestedRootPaths, rootPaths)
        && m_requestedCurrentPath == currentPath;
    if (cacheMatches && !forceRefresh) {
        renderCurrentSnapshot();
        emit refreshed();
        if (m_lastSnapshotAt.isValid()
            && m_lastSnapshotAt.elapsed() < 5000
            && (!m_refreshInFlight
                || sameRequestInFlight)) {
            return;
        }
    }
    if (!forceRefresh
        && sameRequestInFlight) {
        return;
    }

    if (m_cancelToken) {
        m_cancelToken->store(true, std::memory_order_release);
    }
    auto cancelToken =
        std::make_shared<std::atomic_bool>(false);
    m_cancelToken = cancelToken;
    const quint64 generation = ++m_refreshGeneration;
    m_requestedRootPaths = rootPaths;
    m_requestedCurrentPath = currentPath;
    m_refreshInFlight = true;
    if (!cacheMatches) {
        m_nativeView->setLoading(true);
    }

    auto* watcher =
        new QFutureWatcher<Nebula::RelationshipGraph::Snapshot>(
            this);
    m_refreshWatcher = watcher;
    connect(
        watcher,
        &QFutureWatcher<Nebula::RelationshipGraph::Snapshot>::
            finished,
        this,
        [this, watcher, generation, cancelToken, cacheMatches] {
            watcher->deleteLater();
            if (generation != m_refreshGeneration
                || cancelToken->load(std::memory_order_acquire)) {
                return;
            }
            m_refreshWatcher = nullptr;
            m_refreshInFlight = false;
            const Nebula::RelationshipGraph::Snapshot refreshedSnapshot =
                watcher->result();
            const bool unchanged =
                cacheMatches && sameSnapshot(
                    m_snapshot, refreshedSnapshot);
            m_snapshot = refreshedSnapshot;
            m_snapshotRootPaths = m_requestedRootPaths;
            m_snapshotCurrentPath = m_requestedCurrentPath;
            m_hasSnapshot = true;
            m_lastSnapshotAt.start();
            if (!unchanged) {
                renderCurrentSnapshot();
            }
            emit refreshed();
        });
    watcher->setFuture(QtConcurrent::run(
        [rootPaths, currentPath, cancelToken] {
            return Nebula::RelationshipGraph::Builder::build(
                rootPaths,
                currentPath,
                2,
                80,
                [cancelToken] {
                    return cancelToken->load(
                        std::memory_order_acquire);
                });
        }));
}

void RelationshipGraphPageController::applyTheme(bool darkTheme)
{
    m_theme = themeJson(darkTheme);
    m_darkTheme = darkTheme;
    if (m_hasSnapshot) {
        renderCurrentSnapshot();
    }
}

void RelationshipGraphPageController::setVisible(bool visible)
{
    m_visible = visible;
    if (visible && m_hasSnapshot) {
        renderCurrentSnapshot();
        return;
    }
    updateVisibility();
}

void RelationshipGraphPageController::setViewMode(int mode)
{
    int requestedMode = qBound(0, mode, 1);
    if (requestedMode != 0 && !ensureWebView()) {
        requestedMode = 0;
        emit statusMessage(
            tr("关系图谱 Web 视图插件不可用，已切换到原生视图"),
            4000);
    }
    m_viewMode = requestedMode;
    if (m_webView && webActive() && m_hasSnapshot) {
        m_webView->setViewMode(m_viewMode);
        m_webView->render(
            m_snapshot, m_currentPath, m_theme);
    }
    if (!webActive()) {
        if (m_hasSnapshot) {
            m_nativeView->applySnapshot(
                m_snapshot, m_currentPath);
        } else if (m_refreshInFlight) {
            m_nativeView->setLoading(true);
        }
    }
    updateVisibility();
    emit viewModeChanged(m_viewMode, webActive());
}

int RelationshipGraphPageController::viewMode() const
{
    return m_viewMode;
}

bool RelationshipGraphPageController::webActive() const
{
    return m_viewMode != 0;
}

bool RelationshipGraphPageController::ensureWebView()
{
    if (m_webView) {
        return true;
    }
    auto* view = m_viewLoader.createView(m_viewParent);
    if (!view) {
        return false;
    }

    m_webView = view;
    view->setObjectName(
        QStringLiteral("RelationshipGraphWebView"));
    view->hide();
    connect(
        view,
        &Nebula::RelationshipGraph::ViewWidget::noteActivated,
        this, &RelationshipGraphPageController::noteActivated);
    connect(
        view,
        &Nebula::RelationshipGraph::ViewWidget::nativeViewRequested,
        this, [this] { setViewMode(0); });
    connect(
        view,
        &Nebula::RelationshipGraph::ViewWidget::canvasViewRequested,
        this, [this] { setViewMode(1); });
    emit webViewCreated(view);
    updateVisibility();
    return true;
}

void RelationshipGraphPageController::renderCurrentSnapshot()
{
    if (!m_visible) {
        updateVisibility();
        return;
    }
    if (m_hasSnapshot && webActive()
        && !ensureWebView()) {
        m_viewMode = 0;
        emit statusMessage(
            tr("关系图谱 Web 视图插件不可用，已切换到原生视图"),
            4000);
        emit viewModeChanged(m_viewMode, webActive());
    }
    updateVisibility();
    if (!m_hasSnapshot) {
        return;
    }
    if (webActive()) {
        if (m_webView) {
            m_webView->render(
                m_snapshot, m_currentPath, m_theme);
        }
        return;
    }
    m_nativeView->applySnapshot(
        m_snapshot, m_currentPath);
}

void RelationshipGraphPageController::updateVisibility()
{
    if (!m_nativeView) {
        return;
    }
    const bool webVisible =
        m_visible && webActive() && m_webView;
    m_nativeView->setVisible(m_visible && !webVisible);
    if (m_webView) {
        m_webView->setVisible(webVisible);
        if (webVisible) {
            m_webView->raise();
        }
    }
}

QJsonObject RelationshipGraphPageController::themeJson(
    bool darkTheme) const
{
    QJsonObject result;
    result.insert(QStringLiteral("dark"), darkTheme);
    result.insert(
        QStringLiteral("background"),
        themeColor(
            QStringLiteral("appBackground"),
            darkTheme ? "#030711" : "#edf7fb").name());
    result.insert(
        QStringLiteral("surface"),
        themeColor(
            QStringLiteral("appSurface"),
            darkTheme ? "#07111f" : "#f8fcff").name());
    result.insert(
        QStringLiteral("text"),
        themeColor(
            QStringLiteral("appText"),
            darkTheme ? "#dffaff" : "#173247").name());
    result.insert(
        QStringLiteral("muted"),
        themeColor(
            QStringLiteral("appTextMuted"),
            darkTheme ? "#7894a9" : "#648197").name());
    result.insert(
        QStringLiteral("border"),
        themeColor(
            QStringLiteral("appBorder"),
            darkTheme ? "#1b4056" : "#bad8e7").name());
    result.insert(
        QStringLiteral("accent"),
        themeColor(
            QStringLiteral("appAccent"),
            darkTheme ? "#52f7ff" : "#087e9b").name());
    result.insert(
        QStringLiteral("accentSecondary"),
        themeColor(
            QStringLiteral("appCodeText"),
            darkTheme ? "#9b7bff" : "#7651cf").name());
    return result;
}
