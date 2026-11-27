#pragma once
#include <QJsonObject>
#include <functional>
#include <QDateTime>
#include <QVariant>
#include <QColor>
#include <QList>
#include <QMap>
#include <memory>
#include "nebula/design/DBConnects.h"

/********************************************************************/
/* DesignConfig                                                     */
/********************************************************************/
struct DesignConfig {
    QString uuid;
    QString design_id;
    QString design_name;
    QString description;
    QDateTime createdTime;
    QDateTime lastModifiedTime;

    // 设计系统配置
    QJsonObject design_system;   // 设计系统配置（符合DesignSystem格式）

    // 元数据
    QJsonObject metadata;        // 元数据，如作者、版本、标签等

    DesignConfig clone() const {
        DesignConfig config = *this;
        return config;
    }

    QJsonObject toJson() const {
        QJsonObject json;
        json["uuid"] = uuid;
        json["design_id"] = design_id;
        json["design_name"] = design_name;
        json["description"] = description;
        json["createdTime"] = createdTime.toString(Qt::ISODate);
        json["lastModifiedTime"] = lastModifiedTime.toString(Qt::ISODate);

        json["design_system"] = design_system;
        json["metadata"] = metadata;
        return json;
    }

    static DesignConfig fromJson(const QJsonObject& json) {
        DesignConfig config;
        config.uuid = json["uuid"].toString();
        config.design_id = json["design_id"].toString();
        config.design_name = json["design_name"].toString();
        config.description = json["description"].toString();
        config.createdTime = QDateTime::fromString(json["createdTime"].toString(), Qt::ISODate);
        config.lastModifiedTime = QDateTime::fromString(json["lastModifiedTime"].toString(), Qt::ISODate);

        config.design_system = json["design_system"].toObject();
        config.metadata = json["metadata"].toObject();
        return config;
    }

    bool operator==(const DesignConfig& other) const {
        return uuid == other.uuid && design_name == other.design_name;
    }
};

/********************************************************************/
/* DesignTokenValue                                                 */
/********************************************************************/
class DesignTokenValue {
public:
    enum Type {
        Color,
        Dimension,
        FontFamily,
        FontWeight,
        Duration,
        CubicBezier,
        Number,
        String,
        Boolean,
        Asset
    };

    DesignTokenValue();
    explicit DesignTokenValue(Type type, const QVariant& value = QVariant());
    DesignTokenValue(const DesignTokenValue& other);

    Type type() const { return m_type; }
    QVariant value() const { return m_value; }
    QString toString() const;

    // 类型判断
    bool isColor() const { return m_type == Color; }
    bool isDimension() const { return m_type == Dimension; }
    bool isNumber() const { return m_type == Number; }
    bool isAsset() const { return m_type == Asset; }

    // 便捷构造方法
    static DesignTokenValue fromColor(const QColor& color);
    static DesignTokenValue fromDimension(const QString& dimension);
    static DesignTokenValue fromNumber(qreal number);
    static DesignTokenValue fromString(const QString& str);
    static DesignTokenValue fromAsset(const QString& path);

    // 类型安全转换
    QColor toColor() const;
    qreal toNumber() const;
    QString toDimension() const;
    QString toStringValue() const;

    // JSON 序列化
    QJsonObject toJson() const;
    static DesignTokenValue fromJson(const QJsonObject& json);

    // 赋值操作符
    DesignTokenValue& operator=(const DesignTokenValue& other);

    bool operator==(const DesignTokenValue& other) const;
    bool operator!=(const DesignTokenValue& other) const;

private:
    Type m_type;
    QVariant m_value;
    QString m_rawValue;
};

/********************************************************************/
/* DesignToken                                                      */
/********************************************************************/
class DesignToken : public QObject {
    Q_OBJECT
        Q_PROPERTY(QString name READ name CONSTANT)
        Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)
        Q_PROPERTY(QString type READ type WRITE setType NOTIFY typeChanged)

public:
    explicit DesignToken(const QString& name, QObject* parent = nullptr);
    DesignToken(const QString& name, const QString& type, QObject* parent = nullptr);

    void clone(DesignToken* other);

    // 获取令牌路径
    static QString getTokenPathDirect(DesignToken* token);

    // 基本信息
    QString name() const { return m_name; }
    void setName(const QString& name);

    QString description() const { return m_description; }
    void setDescription(const QString& desc);

    QString type() const { return m_type; }
    void setType(const QString& type);

    // 多模式值管理
    void setValue(const QString& mode, const DesignTokenValue& value);
    DesignTokenValue value(const QString& mode = u8"default") const;
    QStringList availableModes() const;
    bool hasMode(const QString& mode) const;

    // 别名/引用支持
    void setReference(const QString& reference);
    QString reference() const { return m_reference; }
    bool isReference() const { return !m_reference.isEmpty(); }

    // 扩展属性
    void setExtension(const QString& key, const QVariant& value);
    QVariant extension(const QString& key) const;
    QVariantMap extensions() const { return m_extensions; }

    // 元数据
    void setMetadata(const QString& key, const QVariant& value);
    QVariant metadata(const QString& key) const;

    // JSON 序列化
    QJsonObject toJson() const;
    static DesignToken* fromJson(const QString& name, const QJsonObject& json, QObject* parent = nullptr);

signals:
    void valueChanged();
    void nameChanged(const QString& name);
    void descriptionChanged(const QString& description);
    void typeChanged(const QString& type);

private:
    QString m_name;
    QString m_description;
    QString m_type;
    QString m_reference;
    QMap<QString, DesignTokenValue> m_values;
    QVariantMap m_extensions;
    QVariantMap m_metadata;
};

/********************************************************************/
/* TokenGroup                                                       */
/********************************************************************/
class TokenGroup : public QObject {
    Q_OBJECT
        Q_PROPERTY(QString name READ name CONSTANT)
        Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)

public:
    explicit TokenGroup(const QString& name, QObject* parent = nullptr);

    void clone(TokenGroup* other);

    static QString getGroupPathInSystem(TokenGroup* group);

    bool isContainsToken(const QString& name);

    // 基本信息
    QString name() const { return m_name; }
    void setName(const QString& name);
    QString description() const { return m_description; }
    void setDescription(const QString& desc);

    // Token 管理
    void addToken(DesignToken* token);
    DesignToken* token(const QString& name) const;
    QList<DesignToken*> tokens() const;
    QStringList tokenNames() const;
    bool containsToken(const QString& name) const;
    void removeToken(const QString& name, bool isDelete = true);

    // 子组管理（支持嵌套结构）
    void addSubgroup(TokenGroup* subgroup);
    TokenGroup* subgroup(const QString& name) const;
    QList<TokenGroup*> subgroups() const;
    QStringList subgroupNames() const;
    bool containsSubgroup(const QString& name) const;
    void removeSubgroup(const QString& name, bool isDelete = true);

    // 查找 token（支持点分隔路径）
    DesignToken* findToken(const QString& path) const;

    // 查找或创建
    DesignToken* findOrCreateToken(const QString& name, const QString& type = QString());

    // 批量操作
    void clearTokens();
    void clearSubgroups();

    // JSON 序列化
    QJsonObject toJson() const;
    static TokenGroup* fromJson(const QString& name, const QJsonObject& json, QObject* parent = nullptr);

    // 遍历支持
    template<typename Func>
    void forEachToken(Func func) const {
        for (DesignToken* token : m_tokens) {
            func(token);
        }
        for (TokenGroup* subgroup : m_subgroups) {
            subgroup->forEachToken(func);
        }
    }

    // 统计
    int tokenCount() const;
    int totalTokenCount() const;

signals:
    void nameChanged(const QString& name);
    void descriptionChanged(const QString& description);
    void tokenAdded(DesignToken* token);
    void tokenRemoved(const QString& tokenName);
    void subgroupAdded(TokenGroup* subgroup);
    void subgroupRemoved(const QString& subgroupName);

private:
    QString m_name;
    QString m_description;
    QList<DesignToken*> m_tokens;
    QList<TokenGroup*> m_subgroups;
};

/********************************************************************/
/* DesignSystem                                                     */
/********************************************************************/
class DesignSystem : public QObject {
    Q_OBJECT
        Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
        Q_PROPERTY(QString currentMode READ currentMode WRITE setCurrentMode NOTIFY currentModeChanged)
        Q_PROPERTY(QStringList availableModes READ availableModes NOTIFY availableModesChanged)
        Q_PROPERTY(QString version READ version WRITE setVersion NOTIFY versionChanged)

public:
    using ValueParser = std::function<DesignTokenValue(const QJsonValue&, const QString& type)>;
    using ValueTransformer = std::function<QString(const QString&, const DesignSystem*)>;

    explicit DesignSystem(QObject* parent = nullptr);
    ~DesignSystem();

    void clone(DesignSystem* other);

    // 基本信息
    QString name() const { return m_name; }
    void setName(const QString& name);

    QString description() const { return m_desc; }
    void setDescription(const QString& desc);

    QString version() const { return m_version; }
    void setVersion(const QString& version);

    bool isContainsGroup(const QString& name);

    // 模式管理
    QString currentMode() const { return m_currentMode; }
    QStringList availableModes() const;
    void setCurrentMode(const QString& mode);
    void addMode(const QString& mode);
    void removeMode(const QString& mode);

    // 加载/保存
    bool loadFromFile(const QString& filePath);
    bool saveToFile(const QString& filePath) const;
    bool loadFromJson(const QJsonObject& json);
    QJsonObject toJson() const;

    // 导入/导出
    bool importFromOldFormat(const QJsonObject& oldJson);
    QJsonObject exportToOldFormat() const;

    // Token 组管理
    void addGroup(TokenGroup* group);
    TokenGroup* group(const QString& name) const;
    QList<TokenGroup*> groups() const;
    QStringList groupNames() const;
    void removeGroup(const QString& name, bool isDelete = true);
    void clearGroups();

    // 查找 Token
    DesignToken* findToken(const QString& tokenPath) const;
    QList<DesignToken*> findAllTokens() const;

    // 解析 Token 值（支持引用和别名）
    DesignTokenValue resolveToken(const QString& tokenPath,
        const QString& mode = QString(),
        int maxDepth = 10) const;

    // 批量解析
    QMap<QString, DesignTokenValue> resolveTokens(const QStringList& tokenPaths,
        const QString& mode = QString()) const;

    // 模板解析
    QString resolveTemplate(const QString& templateStr,
        const QString& mode = QString()) const;

    // 保存为.h文件
    //bool saveToHFile()
    // 快捷方法
    QColor resolveColor(const QString& tokenPath, const QColor& fallback = Qt::black) const;
    int resolvePixelSize(const QString& tokenPath, int fallback = 0) const;
    QString resolveString(const QString& tokenPath, const QString& fallback = QString()) const;
    QString resolveAssetPath(const QString& tokenPath, const QString& fallback = QString()) const;

    // 注册自定义类型解析器
    void registerTypeParser(const QString& type, ValueParser parser);
    void registerValueTransformer(const QString& key, ValueTransformer transformer);

    // 验证
    bool validate() const;
    QStringList validationErrors() const;

    // 统计
    int totalTokenCount() const;
    int groupCount() const;

    // 事件监听
    void beginBatchUpdate();
    void endBatchUpdate();
    bool isBatchUpdating() const { return m_batchUpdateDepth > 0; }

signals:
    void nameChanged(const QString& name);
    void versionChanged(const QString& version);
    void descriptionChanged(const QString& desc);
    void currentModeChanged(const QString& mode);
    void availableModesChanged();
    void tokenChanged(const QString& tokenPath);
    void groupAdded(TokenGroup* group);
    void groupRemoved(const QString& groupName);
    void systemChanged();
    void batchUpdateStarted();
    void batchUpdateFinished();

private:
    // 解析引用（如 {color.primary}）
    DesignTokenValue resolveReference(const QString& reference,
        const QString& currentMode,
        int depth) const;

    // 查找 token 内部实现
    DesignToken* findTokenInternal(const QString& path, TokenGroup* startGroup) const;

    // 更新可用模式列表
    void updateAvailableModes();

    // 发出变化信号
    void emitTokenChanged(const QString& tokenPath);

    void copyDefaultValueToNewMode(DesignToken* token, const QString& newMode);

protected:
    QString m_name;
    QString m_version = u8"1.0.0";
    QString m_desc = u8"";
    QString m_currentMode = u8"default";
    //QMap<QString, TokenGroup*> m_groups;
    QList<TokenGroup*> m_groups;
    QMap<QString, ValueParser> m_typeParsers;
    QMap<QString, ValueTransformer> m_valueTransformers;
    QStringList m_availableModes;
    int m_batchUpdateDepth = 0;

    //friend class DesignSystem;
};

/********************************************************************/
/* DesignConfigMgr                                                  */
/********************************************************************/
class DesignConfigMgr : public QObject
{
    Q_OBJECT

public:
    static DesignConfigMgr* getInstance();

    // 初始化数据库
    bool initialize(const QString& dbPath = "design_config.db");

    // 基本CRUD操作
    bool saveDesignConfig(std::shared_ptr<DesignConfig> config);
    bool updateDesignConfig(std::shared_ptr<DesignConfig> config);
    bool saveOrUpdateDesignConfig(std::shared_ptr<DesignConfig> config);
    bool deleteDesignConfig(const QString& configId);
    std::shared_ptr<DesignConfig> getDesignConfig(const QString& configId);
    QVector<std::shared_ptr<DesignConfig>> getAllDesignConfigs();
    QVector<std::shared_ptr<DesignConfig>> getDesignConfigsByName(const QString& name);

    // 批量操作
    bool saveDesignConfigs(const QVector<std::shared_ptr<DesignConfig>>& configs);
    bool deleteDesignConfigs(const QVector<QString>& configIds);

    // 统计信息
    int getDesignConfigCount();

    QString lastError() const;
    ConnectionInfo connectionInfo() const { return m_connInfo; }
    QSqlDatabase database() const { return m_connObj->getDB(); }

    // 检查设计配置是否存在
    bool designExists(const QString& configId);
    bool designExistsByName(const QString& name);

    // JSON转换
    QByteArray designConfigToJson(std::shared_ptr<DesignConfig> config);
    QByteArray designConfigToDesignSystem(std::shared_ptr<DesignConfig> config);

    std::shared_ptr<DesignConfig> jsonToDesignConfig(const QByteArray& jsonData);

    // 从DesignSystem实例创建配置
    std::shared_ptr<DesignConfig> createFromDesignSystem(DesignSystem* designSystem,
        const QString& name,
        const QString& description = "");

    // 导入导出功能
    bool importFromTokensStudioJson(const QString& filePath, const QString& designName = "");
    bool exportToTokensStudioJson(const QString& configId, const QString& filePath);

signals:
    void designConfigAdded(const QString& configId);
    void designConfigUpdated(const QString& configId);
    void designConfigDeleted(const QString& configId);
    void databaseError(const QString& error);

private:
    DesignConfigMgr(QObject* parent = nullptr);
    ~DesignConfigMgr();

    bool createTables();
    bool checkDatabase();
    std::shared_ptr<DesignConfig> buildDesignConfigFromQuery(const QSqlQuery& query);

private:
    static DesignConfigMgr* m_instance;
    ConnObj* m_connObj;
    ConnectionInfo m_connInfo;
    bool m_initialized;
    QString m_lastError;
};


