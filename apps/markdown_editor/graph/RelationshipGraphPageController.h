#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

#include <nebula/relationship_graph/RelationshipGraph.h>
#include <nebula/relationship_graph/RelationshipGraphViewPlugin.h>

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

    Nebula::RelationshipGraph::GraphWidget* nativeView() const;
    Nebula::RelationshipGraph::ViewWidget* webView() const;
    const Nebula::RelationshipGraph::Snapshot& snapshot() const;

    void refresh(
        const QStringList& rootPaths,
        const QString& currentPath,
        bool darkTheme);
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
    int m_viewMode = 2;
    bool m_visible = false;
};
