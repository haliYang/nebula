#pragma once

#include "nebula/relationship_graph/RelationshipGraph.h"

#include <QJsonObject>
#include <QWidget>
#include <QtPlugin>

class QPluginLoader;

namespace Nebula::RelationshipGraph {

/**
 * @brief 可选关系图谱视图的宿主接口。
 *
 * 核心模块只负责图数据；Canvas 和神经网络等 Web 视图通过插件按需创建。
 */
class ViewWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ViewWidget(QWidget* parent = nullptr)
        : QWidget(parent)
    {
    }

    ~ViewWidget() override = default;

    virtual void setViewMode(int mode) = 0;
    virtual int viewMode() const = 0;
    virtual void render(
        const Snapshot& snapshot,
        const QString& currentPath,
        const QJsonObject& theme) = 0;

signals:
    void noteActivated(const QString& path);
    void nativeViewRequested();
    void canvasViewRequested();
    void neuralViewRequested();
};

class IViewPlugin
{
public:
    virtual ~IViewPlugin() = default;
    virtual QString pluginId() const = 0;
    virtual ViewWidget* createView(QWidget* parent) = 0;
};

/**
 * @brief 按需发现并加载关系图谱 Web 视图插件。
 *
 * 首次 createView() 时才加载 DLL/SO；目录缺失、API 不兼容或加载失败时
 * 返回 nullptr，并通过 errorString() 提供原因。
 */
class ViewPluginLoader final
{
public:
    ViewPluginLoader();
    ~ViewPluginLoader();

    ViewWidget* createView(QWidget* parent);
    QString errorString() const;

private:
    QPluginLoader* m_loader = nullptr;
    IViewPlugin* m_plugin = nullptr;
    QString m_error;
    bool m_discoveryAttempted = false;
    bool m_pluginUnavailable = false;
};

} // namespace Nebula::RelationshipGraph

#define NebulaRelationshipGraphViewPlugin_iid \
    "org.nebula.relationship-graph.view/1.0"

Q_DECLARE_INTERFACE(
    Nebula::RelationshipGraph::IViewPlugin,
    NebulaRelationshipGraphViewPlugin_iid)
