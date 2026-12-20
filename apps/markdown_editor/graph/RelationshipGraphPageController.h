#pragma once

#include <QJsonObject>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>

#include <nebula/relationship_graph/RelationshipGraph.h>
#include <nebula/relationship_graph/RelationshipGraphViewPlugin.h>

#include <atomic>
#include <memory>

class QWidget;

namespace Nebula::RelationshipGraph {
class GraphWidget;
}

class RelationshipGraphPageController final : public QObject
{
    Q_OBJECT

public:
    RelationshipGraphPageController(
        QWidget* viewParent,
        QObject* parent = nullptr);
    ~RelationshipGraphPageController() override;

    Nebula::RelationshipGraph::GraphWidget* nativeView() const;
    Nebula::RelationshipGraph::ViewWidget* webView() const;
    const Nebula::RelationshipGraph::Snapshot& snapshot() const;

    void refresh(
        const QStringList& rootPaths,
        const QString& currentPath,
        bool darkTheme,
        bool forceRefresh = false);
    void applyTheme(bool darkTheme);
    void setVisible(bool visible);
    void setViewMode(int mode);
    int viewMode() const;
    bool webActive() const;

signals:
    void noteActivated(const QString& path);
    void viewModeChanged(int mode, bool webActive);
    void webViewCreated(QWidget* view);
    void statusMessage(const QString& message, int timeout);
    void refreshed();

private:
    bool ensureWebView();
    void renderCurrentSnapshot();
    void updateVisibility();
    QJsonObject themeJson(bool darkTheme) const;

    QWidget* m_viewParent = nullptr;
    Nebula::RelationshipGraph::GraphWidget* m_nativeView = nullptr;
    Nebula::RelationshipGraph::ViewWidget* m_webView = nullptr;
    Nebula::RelationshipGraph::ViewPluginLoader m_viewLoader;
    Nebula::RelationshipGraph::Snapshot m_snapshot;
    QStringList m_rootPaths;
    QString m_currentPath;
    QJsonObject m_theme;
    QFutureWatcher<Nebula::RelationshipGraph::Snapshot>*
        m_refreshWatcher = nullptr;
    std::shared_ptr<std::atomic_bool> m_cancelToken;
    QElapsedTimer m_lastSnapshotAt;
    QStringList m_snapshotRootPaths;
    QString m_snapshotCurrentPath;
    QStringList m_requestedRootPaths;
    QString m_requestedCurrentPath;
    bool m_hasSnapshot = false;
    bool m_refreshInFlight = false;
    bool m_darkTheme = true;
    quint64 m_refreshGeneration = 0;
    int m_viewMode = 1;
    bool m_visible = false;
};
