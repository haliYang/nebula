#include "RelationshipGraphPageController.h"

#include <nebula/relationship_graph/RelationshipGraphViewPlugin.h>
#include <nebula/theme/widget/DesignThemeManager.h>

#include <QJsonObject>
#include <QWidget>

namespace {
QColor themeColor(const QString& token, const char* fallback)
{
    return DesignThemeManager::instance()->color(
        token, QColor(QString::fromLatin1(fallback)));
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
        &Nebula::RelationshipGraph::GraphWidget::neuralPreviewRequested,
        this, [this] { setViewMode(2); });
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
    bool darkTheme)
{
    m_rootPaths = rootPaths;
    m_currentPath = currentPath;
    m_theme = themeJson(darkTheme);
    m_nativeView->setRootPaths(m_rootPaths);
    m_nativeView->refresh(m_currentPath);
    m_snapshot = m_nativeView->snapshot();
    if (m_webView && webActive()) {
        m_webView->render(
            m_snapshot, m_currentPath, m_theme);
    }
    updateVisibility();
    emit refreshed();
}

void RelationshipGraphPageController::applyTheme(bool darkTheme)
{
    m_theme = themeJson(darkTheme);
    if (m_webView && webActive()) {
        m_webView->render(
            m_snapshot, m_currentPath, m_theme);
    }
}

void RelationshipGraphPageController::setVisible(bool visible)
{
    m_visible = visible;
    if (visible && webActive()) {
        ensureWebView();
    }
    updateVisibility();
}

void RelationshipGraphPageController::setViewMode(int mode)
{
    int requestedMode = qBound(0, mode, 2);
    if (requestedMode != 0 && !ensureWebView()) {
        requestedMode = 0;
        emit statusMessage(
            tr("关系图谱 Web 视图插件不可用，已切换到原生视图"),
            4000);
    }
    m_viewMode = requestedMode;
    if (m_webView && webActive() && !m_currentPath.isEmpty()) {
        m_webView->setViewMode(m_viewMode);
        m_webView->render(
            m_snapshot, m_currentPath, m_theme);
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
    connect(
        view,
        &Nebula::RelationshipGraph::ViewWidget::neuralViewRequested,
        this, [this] { setViewMode(2); });
    emit webViewCreated(view);
    updateVisibility();
    return true;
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
