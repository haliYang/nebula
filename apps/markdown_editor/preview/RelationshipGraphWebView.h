#pragma once

#include <QJsonObject>
#include <QWidget>

#include <nebula/relationship_graph/RelationshipGraph.h>

class QLabel;
class QHideEvent;
class QShowEvent;
class QToolButton;
class QWebEngineView;

class RelationshipGraphWebView final : public QWidget
{
    Q_OBJECT

public:
    explicit RelationshipGraphWebView(QWidget* parent = nullptr);

    void setViewMode(int mode);
    int viewMode() const;
    void render(
        const Nebula::RelationshipGraph::Snapshot& snapshot,
        const QString& currentPath,
        const QJsonObject& theme);

signals:
    void noteActivated(const QString& path);
    void nativeViewRequested();
    void canvasViewRequested();
    void neuralViewRequested();

protected:
    void hideEvent(QHideEvent* event) override;
    void showEvent(QShowEvent* event) override;

private:
    void loadCanvasPage();
    void loadNeuralPage();
    void applyGraphData();

    QWebEngineView* m_web = nullptr;
    QLabel* m_summary = nullptr;
    QToolButton* m_backButton = nullptr;
    QToolButton* m_canvasButton = nullptr;
    QToolButton* m_neuralButton = nullptr;
    QString m_canvasTemplate;
    QJsonObject m_pendingGraph;
    QJsonObject m_pendingTheme;
    bool m_pageLoaded = false;
    int m_applyAttempt = 0;
    int m_viewMode = 2;
};
