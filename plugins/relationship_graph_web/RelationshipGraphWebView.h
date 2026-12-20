#pragma once

#include <QJsonObject>
#include <QWidget>

#include <nebula/relationship_graph/RelationshipGraph.h>
#include <nebula/relationship_graph/RelationshipGraphViewPlugin.h>

class QLabel;
class QHideEvent;
class QShowEvent;
class QToolButton;
class QWebEngineView;

class RelationshipGraphWebView final
    : public Nebula::RelationshipGraph::ViewWidget
{
    Q_OBJECT

public:
    explicit RelationshipGraphWebView(QWidget* parent = nullptr);

    void setViewMode(int mode) override;
    int viewMode() const override;
    void render(
        const Nebula::RelationshipGraph::Snapshot& snapshot,
        const QString& currentPath,
        const QJsonObject& theme) override;

protected:
    void hideEvent(QHideEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void loadCanvasPage();
    void applyGraphData();
    void applyThemeData();
    void setPageActive(bool active);

    QWebEngineView* m_web = nullptr;
    QLabel* m_summary = nullptr;
    QToolButton* m_backButton = nullptr;
    QToolButton* m_canvasButton = nullptr;
    QString m_canvasTemplate;
    QJsonObject m_pendingGraph;
    QJsonObject m_pendingTheme;
    QJsonObject m_loadedGraph;
    QJsonObject m_loadedTheme;
    bool m_pageLoaded = false;
    bool m_pageLoading = false;
    int m_applyAttempt = 0;
    int m_viewMode = 1;
};
