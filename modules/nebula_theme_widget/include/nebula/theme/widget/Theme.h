#pragma once
#include <QObject>
#include <QString>
#include <QMap>
#include <QJsonObject>
#include <QVariant>
#include <QSharedPointer>
#include <QList>
#include <QVector>
#include <memory>
#include <QDateTime>
#include <QVariantMap>
#include <QString>
#include <QColor>
#include <QWidget>
#include <QSet>
#include <QMainWindow>
#include <QLocalSocket>
#include <QLocalServer>
#include <QPainter>
#include <QPropertyAnimation>
#include <QParallelAnimationGroup>
#include <QTimer>
#include <QApplication>
#include <QStyle>

#include "nebula/design/DBConnects.h"
#include "nebula/design/Design.h"

/********************************************************************/
/* ThemeConfig                                                      */
/********************************************************************/
struct ThemeConfig {
    QString uuid;
    QString theme_id;
    QString theme_name;
    QString description;
    QDateTime createdTime;
    QDateTime lastModifiedTime;

    // 统一的设计系统配置
    QJsonObject design_system;   // 设计系统配置（符合DesignSystem格式）
    QJsonObject widget_styles;   // 控件样式配置数据

    QVariantMap extraData{};    // 额外数据

    ThemeConfig clone() const {
        ThemeConfig config = *this;
        return config;
    }

    QJsonObject toJson() const {
        QJsonObject json;
        json["uuid"] = uuid;
        json["theme_id"] = theme_id;
        json["theme_name"] = theme_name;
        json["description"] = description;
        json["createdTime"] = createdTime.toString(Qt::ISODate);
        json["lastModifiedTime"] = lastModifiedTime.toString(Qt::ISODate);

        // 使用design_system替代原有的resources和base_colors
        json["design_system"] = design_system;
        json["widget_styles"] = widget_styles;

        json["extraData"] = QJsonObject::fromVariantMap(extraData);

        return json;
    }

    static ThemeConfig fromJson(const QJsonObject& json) {
        ThemeConfig config;
        config.uuid = json["uuid"].toString();
        config.theme_id = json["theme_id"].toString();
        config.theme_name = json["theme_name"].toString();
        config.description = json["description"].toString();
        config.createdTime = QDateTime::fromString(json["createdTime"].toString(), Qt::ISODate);
        config.lastModifiedTime = QDateTime::fromString(json["lastModifiedTime"].toString(), Qt::ISODate);

        // 从design_system字段读取
        config.design_system = json["design_system"].toObject();
        config.widget_styles = json["widget_styles"].toObject();

        config.extraData = json["extraData"].toVariant().toMap();

        return config;
    }

    bool operator==(const ThemeConfig& other) const {
        return uuid == other.uuid && theme_name == other.theme_name;
    }
};

/********************************************************************/
/* WidgetStyleNode                                                  */
/********************************************************************/
class WidgetStyleNode : public QObject
{
    Q_OBJECT
        Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
        Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)
        Q_PROPERTY(QString widgetType READ widgetType WRITE setWidgetType NOTIFY widgetTypeChanged)
        Q_PROPERTY(QString qssString READ qssString WRITE setQssString NOTIFY qssStringChanged)

public:
    explicit WidgetStyleNode(const QString& name, QObject* parent = nullptr);
    WidgetStyleNode(const QString& name, const QString& widgetType, QObject* parent = nullptr);

    // 复制构造
    WidgetStyleNode(const WidgetStyleNode& other);
    WidgetStyleNode& operator=(const WidgetStyleNode& other);

    // 克隆方法
    QSharedPointer<WidgetStyleNode> clone(QObject* newParent = nullptr) const;
    void copyFrom(const WidgetStyleNode& other);

    // 基本信息
    QString name() const { return m_name; }
    void setName(const QString& name);

    QString description() const { return m_description; }
    void setDescription(const QString& description);

    QString widgetType() const { return m_widgetType; }
    void setWidgetType(const QString& type);

    // 样式管理
    QString qssString() const;
    void setQssString(const QString& qss);

    // 多状态样式支持
    void setStateStyle(const QString& state, const QString& qss);
    QString stateStyle(const QString& state) const;
    bool hasState(const QString& state) const;
    QStringList availableStates() const;
    void removeState(const QString& state);
    void clearStates();

    // 扩展属性
    void setExtension(const QString& key, const QVariant& value);
    QVariant extension(const QString& key) const;
    QVariantMap extensions() const { return m_extensions; }

    // 元数据
    void setMetadata(const QString& key, const QVariant& value);
    QVariant metadata(const QString& key) const;
    QVariantMap metadata() const { return m_metadata; }

    // JSON 序列化
    QJsonObject toJson() const;
    static QSharedPointer<WidgetStyleNode> fromJson(const QJsonObject& json, QObject* parent = nullptr);

    // 验证
    bool isValid() const;
    QStringList validationErrors() const;

    // 样式解析辅助
    static QStringList extractReferences(const QString& qss);
    bool containsReference(const QString& tokenPath) const;

signals:
    void nameChanged(const QString& name);
    void descriptionChanged(const QString& description);
    void widgetTypeChanged(const QString& type);
    void qssStringChanged(const QString& qss);
    void styleChanged(const QString& state = QString());
    void extensionsChanged();
    void metadataChanged();

private:
    QString m_name;
    QString m_description;
    QString m_widgetType; // 控件类型，如 "QPushButton", "QLineEdit"
    QMap<QString, QString> m_styles; // 状态 -> QSS，默认状态为 "default"
    QVariantMap m_extensions;
    QVariantMap m_metadata;
};

/********************************************************************/
/* WidgetStyleGroup                                                 */
/********************************************************************/
class WidgetStyleGroup : public QObject
{
    Q_OBJECT
        Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
        Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)

public:
    explicit WidgetStyleGroup(const QString& name, QObject* parent = nullptr);

    // 复制构造
    WidgetStyleGroup(const WidgetStyleGroup& other);
    WidgetStyleGroup& operator=(const WidgetStyleGroup& other);

    // 克隆方法
    QSharedPointer<WidgetStyleGroup> clone(QObject* newParent = nullptr) const;
    void copyFrom(const WidgetStyleGroup& other);

    // 基本信息
    QString name() const { return m_name; }
    void setName(const QString& name);

    QString description() const { return m_description; }
    void setDescription(const QString& description);

    // 节点管理
    void addNode(QSharedPointer<WidgetStyleNode> node);
    void insertNode(int index, QSharedPointer<WidgetStyleNode> node);
    bool removeNode(const QString& name);
    QSharedPointer<WidgetStyleNode> node(const QString& name) const;
    QList<QSharedPointer<WidgetStyleNode>> nodes() const { return m_nodes; }
    QStringList nodeNames() const;
    bool containsNode(const QString& name) const;
    int nodeCount() const { return m_nodes.size(); }

    // 子组管理（支持嵌套）
    void addSubgroup(QSharedPointer<WidgetStyleGroup> subgroup);
    void insertSubgroup(int index, QSharedPointer<WidgetStyleGroup> subgroup);
    bool removeSubgroup(const QString& name);
    QSharedPointer<WidgetStyleGroup> subgroup(const QString& name) const;
    QList<QSharedPointer<WidgetStyleGroup>> subgroups() const { return m_subgroups; }
    QStringList subgroupNames() const;
    bool containsSubgroup(const QString& name) const;
    int subgroupCount() const { return m_subgroups.size(); }

    // 查找（支持点分隔路径，如 "SubGroup.NodeName"）
    QSharedPointer<WidgetStyleNode> findNode(const QString& path) const;
    QSharedPointer<WidgetStyleGroup> findGroup(const QString& path) const;

    // 查找或创建
    QSharedPointer<WidgetStyleNode> findOrCreateNode(const QString& name,
        const QString& widgetType = QString());
    QSharedPointer<WidgetStyleGroup> findOrCreateGroup(const QString& name);

    // 批量操作
    void clearNodes();
    void clearSubgroups();

    // 遍历支持
    template<typename Func>
    void forEachNode(Func func) const {
        for (const auto& node : m_nodes) {
            func(node);
        }
        for (const auto& subgroup : m_subgroups) {
            subgroup->forEachNode(func);
        }
    }

    template<typename Func>
    void forEachGroup(Func func) const {
        for (const auto& subgroup : m_subgroups) {
            func(subgroup);
            subgroup->forEachGroup(func);
        }
    }

    // 统计
    int totalNodeCount() const;
    int totalGroupCount() const;

    // JSON 序列化
    QJsonObject toJson() const;
    static QSharedPointer<WidgetStyleGroup> fromJson(const QJsonObject& json, QObject* parent = nullptr);

signals:
    void nameChanged(const QString& name);
    void descriptionChanged(const QString& description);
    void nodeAdded(QSharedPointer<WidgetStyleNode> node);
    void nodeRemoved(const QString& nodeName);
    void subgroupAdded(QSharedPointer<WidgetStyleGroup> subgroup);
    void subgroupRemoved(const QString& subgroupName);
    void structureChanged();

private:
    QString m_name;
    QString m_description;
    QList<QSharedPointer<WidgetStyleNode>> m_nodes;
    QList<QSharedPointer<WidgetStyleGroup>> m_subgroups;
};

/********************************************************************/
/* WidgetStyleSystem                                                */
/********************************************************************/
class WidgetStyleSystem : public QObject
{
    Q_OBJECT
        Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
        Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)
        Q_PROPERTY(QString version READ version WRITE setVersion NOTIFY versionChanged)

public:
    explicit WidgetStyleSystem(QObject* parent = nullptr);
    ~WidgetStyleSystem();

    // 复制构造
    WidgetStyleSystem(const WidgetStyleSystem& other);
    WidgetStyleSystem& operator=(const WidgetStyleSystem& other);

    // 克隆方法
    QSharedPointer<WidgetStyleSystem> clone(QObject* newParent = nullptr) const;
    void copyFrom(const WidgetStyleSystem& other);

    // 基本信息
    QString name() const { return m_name; }
    void setName(const QString& name);

    QString description() const { return m_description; }
    void setDescription(const QString& description);

    QString version() const { return m_version; }
    void setVersion(const QString& version);

    // 组管理
    void addGroup(QSharedPointer<WidgetStyleGroup> group);
    void insertGroup(int index, QSharedPointer<WidgetStyleGroup> group);
    bool removeGroup(const QString& name);
    QSharedPointer<WidgetStyleGroup> group(const QString& name) const;
    QList<QSharedPointer<WidgetStyleGroup>> groups() const { return m_groups; }
    QStringList groupNames() const;
    bool containsGroup(const QString& name) const;
    int groupCount() const { return m_groups.size(); }

    // 查找（支持完整路径，如 "Buttons.PrimaryButton"）
    QSharedPointer<WidgetStyleNode> findNode(const QString& path) const;
    QSharedPointer<WidgetStyleGroup> findGroup(const QString& path) const;

    // 查找或创建
    QSharedPointer<WidgetStyleNode> findOrCreateNode(const QString& path,
        const QString& widgetType = QString());
    QSharedPointer<WidgetStyleGroup> findOrCreateGroup(const QString& path);

    // 批量操作
    void clearGroups();
    void clearGroupRecursive(QSharedPointer<WidgetStyleGroup> group);

    // 遍历支持
    template<typename Func>
    void forEachNode(Func func) const {
        for (const auto& group : m_groups) {
            group->forEachNode(func);
        }
    }

    template<typename Func>
    void forEachGroup(Func func) const {
        for (const auto& group : m_groups) {
            func(group);
            group->forEachGroup(func);
        }
    }

    // 统计
    int totalNodeCount() const;
    int totalGroupCount() const;

    // JSON 序列化
    QJsonObject toJson() const;
    static QSharedPointer<WidgetStyleSystem> fromJson(const QJsonObject& json, QObject* parent = nullptr);

    // 从旧格式转换
    static QSharedPointer<WidgetStyleSystem> fromOldFormat(const QJsonObject& oldWidgetStyles, QObject* parent = nullptr);

    QJsonObject toOldFormat() const;

    // 验证
    bool isValid() const;
    QStringList validationErrors() const;

    // 事件监听
    void beginBatchUpdate();
    void endBatchUpdate();
    bool isBatchUpdating() const { return m_batchUpdateDepth > 0; }

signals:
    void nameChanged(const QString& name);
    void descriptionChanged(const QString& description);
    void versionChanged(const QString& version);
    void groupAdded(QSharedPointer<WidgetStyleGroup> group);
    void groupRemoved(const QString& groupName);
    void nodeAdded(const QString& nodePath);
    void nodeRemoved(const QString& nodePath);
    void systemChanged();
    void batchUpdateStarted();
    void batchUpdateFinished();

private:
    // 解析路径
    QStringList parsePath(const QString& path) const;

    void clearAllChildren(QObject* obj);

private:
    QString m_name;
    QString m_description = u8"控件样式系统";
    QString m_version = u8"1.0.0";
    QList<QSharedPointer<WidgetStyleGroup>> m_groups;
    int m_batchUpdateDepth = 0;
};

/********************************************************************/
/* ThemeConfigMgr                                                   */
/********************************************************************/
class ThemeConfigMgr : public QObject
{
    Q_OBJECT

public:
    static ThemeConfigMgr* getInstance();

    // 初始化数据库
    bool initialize(const QString& dbPath = "theme_config.db");

    // 基本CRUD操作
    bool saveThemeConfig(std::shared_ptr<ThemeConfig> config);
    bool updateThemeConfig(std::shared_ptr<ThemeConfig> config);
    bool saveOrUpdateThemeConfig(std::shared_ptr<ThemeConfig> config);
    bool deleteThemeConfig(const QString& configId);
    std::shared_ptr<ThemeConfig> getThemeConfig(const QString& configId);
    QVector<std::shared_ptr<ThemeConfig>> getAllThemeConfigs();
    QVector<std::shared_ptr<ThemeConfig>> getThemeConfigsByName(const QString& name);

    // 批量操作
    bool saveThemeConfigs(const QVector<std::shared_ptr<ThemeConfig>>& configs);
    bool deleteThemeConfigs(const QVector<QString>& configIds);

    // 统计信息
    int getThemeConfigCount();

    QString lastError() const;
    ConnectionInfo connectionInfo() const { return m_connInfo; }
    QSqlDatabase database() const { return m_connObj->getDB(); }

    // 检查主题是否存在
    bool themeExists(const QString& configId);
    bool themeExistsByName(const QString& name);

    // JSON转换
    QByteArray themeConfigToJson(std::shared_ptr<ThemeConfig> config);
    QByteArray themeConfigToDesignSystem(std::shared_ptr<ThemeConfig> config);
    QByteArray themeConfigToWidgetStyles(std::shared_ptr<ThemeConfig> config);
    QByteArray themeConfigToExtraData(std::shared_ptr<ThemeConfig> config);

    std::shared_ptr<ThemeConfig> jsonToThemeConfig(const QByteArray& jsonData);
    std::shared_ptr<ThemeConfig> qssToThemeConfig(const QString& qss_filename);

private:
    ThemeConfigMgr(QObject* parent = nullptr);
    ~ThemeConfigMgr();

    bool createTables();
    bool checkDatabase();
    std::shared_ptr<ThemeConfig> buildThemeConfigFromQuery(const QSqlQuery& query);

public:
    // 从旧格式转换到新格式的辅助方法
    static QJsonObject convertOldToDesignSystemFormat(const QJsonObject& oldBaseColors,
        const QJsonObject& oldResources);

private:
    static ThemeConfigMgr* m_instance;
    ConnObj* m_connObj;
    ConnectionInfo m_connInfo;
    bool m_initialized;
    QString m_lastError;
};

/********************************************************************/
/* ThemeConfigMgr                                                   */
/********************************************************************/
class ThemeManager : public QObject
{
    Q_OBJECT

public:
    enum ThemeType {
        Default = 0,
        DarkBlue,
        Light,
        DarkGray,
        Custom
    };

    static ThemeManager* instance();

    // 获取DesignSystem实例
    DesignSystem* designSystem() const { return m_designSystem; }

    static QString getOutputWidgetStyle(const QJsonObject& jsonData, const QString& widgetStyleName, const QString& currentSelectMode);

    QJsonObject getCurrentThemeConfig() const { return m_currentThemeConfig; }

    // 主题管理
    bool loadTheme(ThemeType themeType);
    bool loadThemeFromFile(const QString& configPath);
    bool loadThemeFromJson(const QJsonObject& jsonData);
    ThemeType currentTheme() const { return m_currentTheme; };

    // 样式获取接口
    QString getWidgetStyle(const QString& widgetType);

    // 颜色获取 - 现在通过DesignSystem解析
    QColor getColor(const QString& tokenPath);

    // 资源获取 - 现在通过DesignSystem解析
    QString getResourcePath(const QString& tokenPath);

signals:
    void themeChanged(ThemeManager::ThemeType theme);
    void themeLoadError(const QString& error);

private:
    explicit ThemeManager(QObject* parent = nullptr);
    ~ThemeManager();  // 新增析构函数
    void loadDefaultThemes();

    QString getThemeConfigPath(ThemeType themeType);

    // 样式解析相关方法
    QString resolveStyleRecursively(const QString& widgetType,
        const QJsonObject& widgetStyles,
        QSet<QString>& processedTypes);

    // 通过DesignSystem解析模板
    QString resolveDesignSystemTemplate(const QString& templateStr);

    // 从旧格式迁移到新格式
    bool migrateOldFormatToDesignSystem(const QJsonObject& oldConfig);
    QString migrateStyleReferences(const QString& oldStyle,
        const QJsonObject& oldColors,
        const QJsonObject& oldResources);

    static ThemeManager* m_instance;
    ThemeType m_currentTheme;
    QJsonObject m_currentThemeConfig;
    DesignSystem* m_designSystem;  // 新增：DesignSystem实例
};

/********************************************************************/
/* ThemedWidget                                                     */
/********************************************************************/
class ThemedWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ThemedWidget(const QString& widgetType, QWidget* parent = nullptr);
    virtual ~ThemedWidget();

protected:
    virtual void applyTheme();
    QString getWidgetType() const { return m_widgetType; }

private slots:
    void onThemeChanged(ThemeManager::ThemeType theme);

private:
    QString m_widgetType;
};

/********************************************************************/
/* ThemedMainWindow                                                 */
/********************************************************************/
class ThemedMainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit ThemedMainWindow(const QString& widgetType, QWidget* parent = nullptr);
    virtual ~ThemedMainWindow();

protected:
    virtual void applyTheme();
    QString getWidgetType() const { return m_widgetType; }

private slots:
    void onThemeChanged(ThemeManager::ThemeType theme);

private:
    QString m_widgetType;
};

/********************************************************************/
/* ThemeClient                                                      */
/********************************************************************/
class ThemeClient : public QObject
{
    Q_OBJECT

public:
    explicit ThemeClient(QObject* parent = nullptr);
    ~ThemeClient();

    bool connectToServer(const QString& serverName = "ThemeMasterServer");
    void disconnectFromServer();

    // 发送主题变更通知
    void notifyThemeChanged();

    // 从服务端应用主题
    void applyThemeFromServer();

signals:
    void themeUpdated(const QJsonObject& themeConfig);
    void connected();
    void disconnected();
    void errorOccurred(const QString& error);

private slots:
    void handleConnected();
    void handleDisconnected();
    void readServerData();

private:
    QLocalSocket* m_socket;
    QString m_serverName;

    void processServerMessage(const QString& message);
};

/********************************************************************/
/* ThemeServer                                                      */
/********************************************************************/
class ThemeServer : public QObject
{
    Q_OBJECT

public:
    ~ThemeServer();

    static ThemeServer* ThemeServer::getInstance()
    {
        static ThemeServer server;
        return &server;
    }

    bool startServer(const QString& serverName = "ThemeMasterServer");
    void stopServer();

    void broadcastTheme(const QJsonObject& themeConfig);

    // 发送主题更新到所有连接的客户端
    void broadcastThemeUpdate(const QJsonObject& themeConfig);
    void broadcastThemeUpdate(const QString& configPath);

signals:
    void clientThemeChanged();

private slots:
    void handleNewConnection();
    void handleClientDisconnected();
    void readClientData();

private:
    explicit ThemeServer(QObject* parent = nullptr);

    QLocalServer* m_server;
    QList<QLocalSocket*> m_clients;

    // 解析客户端请求
    void processClientRequest(QLocalSocket* client, const QString& request);
};

/********************************************************************/
/* ThemeTransition                                                  */
/********************************************************************/
/**
 * @brief 主题切换动画蒙版组件
 *
 * 使用覆盖式渲染实现非侵入式主题切换动画效果
 */
class ThemeTransition : public QWidget
{
    Q_OBJECT
        Q_PROPERTY(qreal circleRadius READ circleRadius WRITE setCircleRadius)
        Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity)

public:
    enum class AnimationType {
        Ripple,      // 涟漪扩散
        Fade,        // 淡入淡出
        SlideLeft,   // 从左滑出
        SlideRight,  // 从右滑出
        Circle       // 圆形展开
    };
    Q_ENUM(AnimationType)

        explicit ThemeTransition(QWidget* parent = nullptr);

    /**
     * @brief 启动主题切换动画
     * @param centerPoint 动画中心点（通常是鼠标点击位置）
     * @param type 动画类型
     * @param duration 动画时长（毫秒）
     */
    void startTransition(const QPoint& centerPoint,
        AnimationType type = AnimationType::Ripple,
        int duration = 300);

    /// 允许调用方提供旧/新主题快照，避免动画依赖透明窗口透底。
    void setTransitionSnapshots(const QPixmap& from, const QPixmap& to);

    /**
     * @brief 设置动画颜色
     * @param color 蒙版颜色
     */
    void setMaskColor(const QColor& color) { m_maskColor = color; }

    /**
     * @brief 是否启用模糊效果
     */
    void setBlurEnabled(bool enabled) { m_blurEnabled = enabled; }

signals:
    void transitionFinished();

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void updateSnapshot();
    void setupAnimations();
    void drawRippleEffect(QPainter* painter);
    void drawCircleEffect(QPainter* painter);
    void drawFadeEffect(QPainter* painter);
    void drawSlideEffect(QPainter* painter);

    // 属性访问器
    qreal circleRadius() const { return m_circleRadius; }
    void setCircleRadius(qreal radius);
    qreal opacity() const { return m_opacity; }
    void setOpacity(qreal opacity);

private slots:
    void onAnimationFinished();
    void onParentResized();

private:
    AnimationType m_type = AnimationType::Ripple;
    QPoint m_centerPoint;
    QPixmap m_snapshot;
    QPixmap m_targetSnapshot;
    QColor m_maskColor{ 0, 0, 0, 30 };

    // 动画属性
    qreal m_circleRadius = 0.0;
    qreal m_opacity = 1.0;
    int m_slideOffset = 0;

    QPropertyAnimation* m_radiusAnimation = nullptr;
    QPropertyAnimation* m_opacityAnimation = nullptr;
    QParallelAnimationGroup* m_animationGroup = nullptr;

    bool m_blurEnabled = true;
    int m_duration = 300;
    bool m_isAnimating = false;
    bool m_hasCustomSnapshots = false;

    static constexpr int MAX_BLUR_RADIUS = 20;
};


