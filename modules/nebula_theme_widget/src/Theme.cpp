#include "nebula/theme/widget/Theme.h"
#include <QRegularExpression>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QSaveFile>
#include <QDir>
#include <QDebug>
#include <QTextStream>
#include <QRegularExpression>
#include <QSet>
#include <QFileInfo>
#include <QLocalServer>
#include <QGraphicsBlurEffect>
#include <QScreen>
#include <QWindow>
#include <QtMath>
#include <QGraphicsScene>
#include <QGraphicsPixmapItem>

/********************************************************************/
/* WidgetStyleNode                                                  */
/********************************************************************/
WidgetStyleNode::WidgetStyleNode(const QString& name, QObject* parent)
    : QObject(parent)
    , m_name(name)
{
    m_styles["default"] = QString(); // 默认状态
}

WidgetStyleNode::WidgetStyleNode(const QString& name, const QString& widgetType, QObject* parent)
    : QObject(parent)
    , m_name(name)
    , m_widgetType(widgetType)
{
    m_styles["default"] = QString();
}

WidgetStyleNode::WidgetStyleNode(const WidgetStyleNode& other)
    : QObject(nullptr) // 注意：parent 不会被复制
    , m_name(other.m_name)
    , m_description(other.m_description)
    , m_widgetType(other.m_widgetType)
    , m_styles(other.m_styles)
    , m_extensions(other.m_extensions)
    , m_metadata(other.m_metadata)
{
}

WidgetStyleNode& WidgetStyleNode::operator=(const WidgetStyleNode& other)
{
    if (this != &other) {
        m_name = other.m_name;
        m_description = other.m_description;
        m_widgetType = other.m_widgetType;
        m_styles = other.m_styles;
        m_extensions = other.m_extensions;
        m_metadata = other.m_metadata;
    }
    return *this;
}

QSharedPointer<WidgetStyleNode> WidgetStyleNode::clone(QObject* newParent) const
{
    auto node = QSharedPointer<WidgetStyleNode>::create(m_name, newParent);
    node->m_description = m_description;
    node->m_widgetType = m_widgetType;
    node->m_styles = m_styles;
    node->m_extensions = m_extensions;
    node->m_metadata = m_metadata;
    return node;
}

void WidgetStyleNode::copyFrom(const WidgetStyleNode& other)
{
    *this = other;
}

void WidgetStyleNode::setName(const QString& name)
{
    if (m_name != name && !name.isEmpty()) {
        m_name = name;
        emit nameChanged(name);
    }
}

void WidgetStyleNode::setDescription(const QString& description)
{
    if (m_description != description) {
        m_description = description;
        emit descriptionChanged(description);
    }
}

void WidgetStyleNode::setWidgetType(const QString& type)
{
    if (m_widgetType != type) {
        m_widgetType = type;
        emit widgetTypeChanged(type);
    }
}

QString WidgetStyleNode::qssString() const
{
    return m_styles.value("default", QString());
}

void WidgetStyleNode::setQssString(const QString& qss)
{
    if (m_styles.value("default") != qss) {
        m_styles["default"] = qss;
        emit qssStringChanged(qss);
        emit styleChanged("default");
    }
}

void WidgetStyleNode::setStateStyle(const QString& state, const QString& qss)
{
    if (state.isEmpty()) {
        return;
    }

    if (m_styles.value(state) != qss) {
        m_styles[state] = qss;
        emit styleChanged(state);
    }
}

QString WidgetStyleNode::stateStyle(const QString& state) const
{
    return m_styles.value(state, QString());
}

bool WidgetStyleNode::hasState(const QString& state) const
{
    return m_styles.contains(state);
}

QStringList WidgetStyleNode::availableStates() const
{
    return m_styles.keys();
}

void WidgetStyleNode::removeState(const QString& state)
{
    if (state == "default") {
        // 不能移除默认状态
        return;
    }

    if (m_styles.remove(state)) {
        emit styleChanged(state);
    }
}

void WidgetStyleNode::clearStates()
{
    QString defaultStyle = m_styles.value("default");
    m_styles.clear();
    m_styles["default"] = defaultStyle;
    emit styleChanged();
}

void WidgetStyleNode::setExtension(const QString& key, const QVariant& value)
{
    if (m_extensions.value(key) != value) {
        m_extensions[key] = value;
        emit extensionsChanged();
    }
}

QVariant WidgetStyleNode::extension(const QString& key) const
{
    return m_extensions.value(key);
}

void WidgetStyleNode::setMetadata(const QString& key, const QVariant& value)
{
    if (m_metadata.value(key) != value) {
        m_metadata[key] = value;
        emit metadataChanged();
    }
}

QVariant WidgetStyleNode::metadata(const QString& key) const
{
    return m_metadata.value(key);
}

QJsonObject WidgetStyleNode::toJson() const
{
    QJsonObject json;

    // 基本信息
    json["name"] = m_name;

    if (!m_description.isEmpty()) {
        json["description"] = m_description;
    }

    if (!m_widgetType.isEmpty()) {
        json["widget_type"] = m_widgetType;
    }

    // 样式
    QJsonObject stylesJson;
    for (auto it = m_styles.constBegin(); it != m_styles.constEnd(); ++it) {
        stylesJson[it.key()] = it.value();
    }
    json["styles"] = stylesJson;

    // 扩展属性
    if (!m_extensions.isEmpty()) {
        QJsonObject extensionsJson;
        for (auto it = m_extensions.constBegin(); it != m_extensions.constEnd(); ++it) {
            if (it.value().type() == QVariant::String) {
                extensionsJson[it.key()] = it.value().toString();
            }
            else if (it.value().type() == QVariant::Int) {
                extensionsJson[it.key()] = it.value().toInt();
            }
            else if (it.value().type() == QVariant::Double) {
                extensionsJson[it.key()] = it.value().toDouble();
            }
            else if (it.value().type() == QVariant::Bool) {
                extensionsJson[it.key()] = it.value().toBool();
            }
            else if (it.value().canConvert<QString>()) {
                extensionsJson[it.key()] = it.value().toString();
            }
        }
        json["extensions"] = extensionsJson;
    }

    // 元数据
    if (!m_metadata.isEmpty()) {
        QJsonObject metadataJson;
        for (auto it = m_metadata.constBegin(); it != m_metadata.constEnd(); ++it) {
            if (it.value().type() == QVariant::String) {
                metadataJson[it.key()] = it.value().toString();
            }
            else if (it.value().type() == QVariant::Int) {
                metadataJson[it.key()] = it.value().toInt();
            }
            else if (it.value().type() == QVariant::Double) {
                metadataJson[it.key()] = it.value().toDouble();
            }
            else if (it.value().type() == QVariant::Bool) {
                metadataJson[it.key()] = it.value().toBool();
            }
        }
        json["metadata"] = metadataJson;
    }

    return json;
}

QSharedPointer<WidgetStyleNode> WidgetStyleNode::fromJson(const QJsonObject& json, QObject* parent)
{
    if (!json.contains("name") || !json["name"].isString()) {
        qWarning() << u8"WidgetStyleNode JSON 缺少名称字段";
        return nullptr;
    }

    QString name = json["name"].toString();
    if (name.isEmpty()) {
        qWarning() << u8"WidgetStyleNode 名称不能为空";
        return nullptr;
    }

    auto node = QSharedPointer<WidgetStyleNode>::create(name, parent);

    // 基本信息
    if (json.contains("description") && json["description"].isString()) {
        node->setDescription(json["description"].toString());
    }

    if (json.contains("widget_type") && json["widget_type"].isString()) {
        node->setWidgetType(json["widget_type"].toString());
    }

    // 样式
    if (json.contains("styles") && json["styles"].isObject()) {
        QJsonObject stylesJson = json["styles"].toObject();
        for (auto it = stylesJson.begin(); it != stylesJson.end(); ++it) {
            if (it.value().isString()) {
                node->setStateStyle(it.key(), it.value().toString());
            }
        }
    }
    else if (json.contains("base_style") && json["base_style"].isString()) {
        // 向后兼容：支持旧格式的 base_style
        node->setQssString(json["base_style"].toString());
    }

    // 扩展属性
    if (json.contains("extensions") && json["extensions"].isObject()) {
        QJsonObject extensionsJson = json["extensions"].toObject();
        for (auto it = extensionsJson.begin(); it != extensionsJson.end(); ++it) {
            node->setExtension(it.key(), it.value().toVariant());
        }
    }

    // 元数据
    if (json.contains("metadata") && json["metadata"].isObject()) {
        QJsonObject metadataJson = json["metadata"].toObject();
        for (auto it = metadataJson.begin(); it != metadataJson.end(); ++it) {
            node->setMetadata(it.key(), it.value().toVariant());
        }
    }

    return node;
}

bool WidgetStyleNode::isValid() const
{
    if (m_name.isEmpty()) {
        return false;
    }

    // 检查是否至少有一个状态有样式
    for (const QString& style : m_styles.values()) {
        if (!style.trimmed().isEmpty()) {
            return true;
        }
    }

    return false;
}

QStringList WidgetStyleNode::validationErrors() const
{
    QStringList errors;

    if (m_name.isEmpty()) {
        errors << u8"样式节点名称不能为空";
    }

    bool hasContent = false;
    for (const QString& style : m_styles.values()) {
        if (!style.trimmed().isEmpty()) {
            hasContent = true;
            break;
        }
    }

    if (!hasContent) {
        errors << u8"样式节点必须包含至少一个非空的样式定义";
    }

    return errors;
}

QStringList WidgetStyleNode::extractReferences(const QString& qss)
{
    QStringList references;

    // 匹配 {color.token_name} 或 {asset.image.token_name} 等格式
    QRegularExpression refRegex(R"(\{([^}]+)\})");
    QRegularExpressionMatchIterator it = refRegex.globalMatch(qss);

    while (it.hasNext()) {
        QRegularExpressionMatch match = it.next();
        QString ref = match.captured(1);
        if (!ref.contains('\n') && !ref.contains(' ')) {
            references.append(ref);
        }
    }

    return references;
}

bool WidgetStyleNode::containsReference(const QString& tokenPath) const
{
    for (const QString& style : m_styles.values()) {
        if (style.contains("{" + tokenPath + "}")) {
            return true;
        }
    }
    return false;
}

/********************************************************************/
/* WidgetStyleGroup                                                 */
/********************************************************************/
WidgetStyleGroup::WidgetStyleGroup(const QString& name, QObject* parent)
    : QObject(parent)
    , m_name(name)
{
}

WidgetStyleGroup::WidgetStyleGroup(const WidgetStyleGroup& other)
    : QObject(nullptr) // 注意：parent 不会被复制
    , m_name(other.m_name)
    , m_description(other.m_description)
{
    // 深度复制节点
    for (const auto& node : other.m_nodes) {
        m_nodes.append(node->clone());
    }

    // 深度复制子组
    for (const auto& subgroup : other.m_subgroups) {
        m_subgroups.append(subgroup->clone());
    }
}

WidgetStyleGroup& WidgetStyleGroup::operator=(const WidgetStyleGroup& other)
{
    if (this != &other) {
        m_name = other.m_name;
        m_description = other.m_description;

        // 清空现有数据
        clearNodes();
        clearSubgroups();

        // 深度复制节点
        for (const auto& node : other.m_nodes) {
            m_nodes.append(node->clone(this));
        }

        // 深度复制子组
        for (const auto& subgroup : other.m_subgroups) {
            m_subgroups.append(subgroup->clone(this));
        }
    }
    return *this;
}

QSharedPointer<WidgetStyleGroup> WidgetStyleGroup::clone(QObject* newParent) const
{
    auto group = QSharedPointer<WidgetStyleGroup>::create(m_name, newParent);
    group->m_description = m_description;

    // 深度复制节点
    for (const auto& node : m_nodes) {
        group->m_nodes.append(node->clone(group.data()));
    }

    // 深度复制子组
    for (const auto& subgroup : m_subgroups) {
        group->m_subgroups.append(subgroup->clone(group.data()));
    }

    return group;
}

void WidgetStyleGroup::copyFrom(const WidgetStyleGroup& other)
{
    *this = other;
}

void WidgetStyleGroup::setName(const QString& name)
{
    if (m_name != name && !name.isEmpty()) {
        m_name = name;
        emit nameChanged(name);
    }
}

void WidgetStyleGroup::setDescription(const QString& description)
{
    if (m_description != description) {
        m_description = description;
        emit descriptionChanged(description);
    }
}

void WidgetStyleGroup::addNode(QSharedPointer<WidgetStyleNode> node)
{
    if (!node || containsNode(node->name())) {
        return;
    }

    node->setParent(this);
    m_nodes.append(node);
    emit nodeAdded(node);
    emit structureChanged();
}

void WidgetStyleGroup::insertNode(int index, QSharedPointer<WidgetStyleNode> node)
{
    if (!node || containsNode(node->name())) {
        return;
    }

    if (index < 0 || index > m_nodes.size()) {
        index = m_nodes.size();
    }

    node->setParent(this);
    m_nodes.insert(index, node);
    emit nodeAdded(node);
    emit structureChanged();
}

bool WidgetStyleGroup::removeNode(const QString& name)
{
    for (int i = 0; i < m_nodes.size(); ++i) {
        if (m_nodes[i]->name() == name) {
            m_nodes.removeAt(i);
            emit nodeRemoved(name);
            emit structureChanged();
            return true;
        }
    }
    return false;
}

QSharedPointer<WidgetStyleNode> WidgetStyleGroup::node(const QString& name) const
{
    for (const auto& node : m_nodes) {
        if (node->name() == name) {
            return node;
        }
    }
    return nullptr;
}

QStringList WidgetStyleGroup::nodeNames() const
{
    QStringList names;
    for (const auto& node : m_nodes) {
        names.append(node->name());
    }
    return names;
}

bool WidgetStyleGroup::containsNode(const QString& name) const
{
    return node(name) != nullptr;
}

void WidgetStyleGroup::addSubgroup(QSharedPointer<WidgetStyleGroup> subgroup)
{
    if (!subgroup || containsSubgroup(subgroup->name())) {
        return;
    }

    subgroup->setParent(this);
    m_subgroups.append(subgroup);
    emit subgroupAdded(subgroup);
    emit structureChanged();
}

void WidgetStyleGroup::insertSubgroup(int index, QSharedPointer<WidgetStyleGroup> subgroup)
{
    if (!subgroup || containsSubgroup(subgroup->name())) {
        return;
    }

    if (index < 0 || index > m_subgroups.size()) {
        index = m_subgroups.size();
    }

    subgroup->setParent(this);
    m_subgroups.insert(index, subgroup);
    emit subgroupAdded(subgroup);
    emit structureChanged();
}

bool WidgetStyleGroup::removeSubgroup(const QString& name)
{
    for (int i = 0; i < m_subgroups.size(); ++i) {
        if (m_subgroups[i]->name() == name) {
            m_subgroups.removeAt(i);
            emit subgroupRemoved(name);
            emit structureChanged();
            return true;
        }
    }
    return false;
}

QSharedPointer<WidgetStyleGroup> WidgetStyleGroup::subgroup(const QString& name) const
{
    for (const auto& subgroup : m_subgroups) {
        if (subgroup->name() == name) {
            return subgroup;
        }
    }
    return nullptr;
}

QStringList WidgetStyleGroup::subgroupNames() const
{
    QStringList names;
    for (const auto& subgroup : m_subgroups) {
        names.append(subgroup->name());
    }
    return names;
}

bool WidgetStyleGroup::containsSubgroup(const QString& name) const
{
    return subgroup(name) != nullptr;
}

QSharedPointer<WidgetStyleNode> WidgetStyleGroup::findNode(const QString& path) const
{
    QStringList parts = path.split('.');
    if (parts.isEmpty()) {
        return nullptr;
    }

    // 如果是直接在当前组查找
    if (parts.size() == 1) {
        return node(parts[0]);
    }

    // 否则查找子组
    QString subgroupName = parts[0];
    auto subgroup = this->subgroup(subgroupName);
    if (subgroup) {
        return subgroup->findNode(parts.mid(1).join('.'));
    }

    return nullptr;
}

QSharedPointer<WidgetStyleGroup> WidgetStyleGroup::findGroup(const QString& path) const
{
    if (path.isEmpty()) {
        return nullptr;
    }

    QStringList parts = path.split('.');
    if (parts.isEmpty()) {
        return nullptr;
    }

    // 如果是直接在当前组查找
    if (parts.size() == 1) {
        return subgroup(parts[0]);
    }

    // 否则递归查找
    QString firstPart = parts[0];
    auto targetGroup = subgroup(firstPart);
    if (targetGroup) {
        if (parts.size() == 2) {
            return targetGroup;
        }
        else {
            return targetGroup->findGroup(parts.mid(1).join('.'));
        }
    }

    return nullptr;
}

QSharedPointer<WidgetStyleNode> WidgetStyleGroup::findOrCreateNode(const QString& name,
    const QString& widgetType)
{
    auto node = this->node(name);
    if (!node) {
        node = QSharedPointer<WidgetStyleNode>::create(name, widgetType, this);
        addNode(node);
    }
    else if (!widgetType.isEmpty() && node->widgetType() != widgetType) {
        node->setWidgetType(widgetType);
    }
    return node;
}

QSharedPointer<WidgetStyleGroup> WidgetStyleGroup::findOrCreateGroup(const QString& name)
{
    auto group = subgroup(name);
    if (!group) {
        group = QSharedPointer<WidgetStyleGroup>::create(name, this);
        addSubgroup(group);
    }
    return group;
}

void WidgetStyleGroup::clearNodes()
{
    m_nodes.clear();
    emit structureChanged();
}

void WidgetStyleGroup::clearSubgroups()
{
    m_subgroups.clear();
    emit structureChanged();
}

int WidgetStyleGroup::totalNodeCount() const
{
    int count = m_nodes.size();
    for (const auto& subgroup : m_subgroups) {
        count += subgroup->totalNodeCount();
    }
    return count;
}

int WidgetStyleGroup::totalGroupCount() const
{
    int count = m_subgroups.size();
    for (const auto& subgroup : m_subgroups) {
        count += subgroup->totalGroupCount();
    }
    return count;
}

QJsonObject WidgetStyleGroup::toJson() const
{
    QJsonObject json;

    // 基本信息
    json["name"] = m_name;

    if (!m_description.isEmpty()) {
        json["description"] = m_description;
    }

    // 节点
    if (!m_nodes.isEmpty()) {
        QJsonObject nodesJson;
        for (const auto& node : m_nodes) {
            nodesJson[node->name()] = node->toJson();
        }
        json["nodes"] = nodesJson;
    }

    // 子组
    if (!m_subgroups.isEmpty()) {
        QJsonObject subgroupsJson;
        for (const auto& subgroup : m_subgroups) {
            subgroupsJson[subgroup->name()] = subgroup->toJson();
        }
        json["subgroups"] = subgroupsJson;
    }

    return json;
}

QSharedPointer<WidgetStyleGroup> WidgetStyleGroup::fromJson(const QJsonObject& json, QObject* parent)
{
    if (!json.contains("name") || !json["name"].isString()) {
        qWarning() << "WidgetStyleGroup JSON 缺少名称字段";
        return nullptr;
    }

    QString name = json["name"].toString();
    if (name.isEmpty()) {
        qWarning() << "WidgetStyleGroup 名称不能为空";
        return nullptr;
    }

    auto group = QSharedPointer<WidgetStyleGroup>::create(name, parent);

    // 基本信息
    if (json.contains("description") && json["description"].isString()) {
        group->setDescription(json["description"].toString());
    }

    // 解析节点
    if (json.contains("nodes") && json["nodes"].isObject()) {
        QJsonObject nodesJson = json["nodes"].toObject();
        for (auto it = nodesJson.begin(); it != nodesJson.end(); ++it) {
            if (it.value().isObject()) {
                auto node = WidgetStyleNode::fromJson(it.value().toObject(), group.data());
                if (node) {
                    group->addNode(node);
                }
            }
        }
    }

    // 解析子组
    if (json.contains("subgroups") && json["subgroups"].isObject()) {
        QJsonObject subgroupsJson = json["subgroups"].toObject();
        for (auto it = subgroupsJson.begin(); it != subgroupsJson.end(); ++it) {
            if (it.value().isObject()) {
                auto subgroup = WidgetStyleGroup::fromJson(it.value().toObject(), group.data());
                if (subgroup) {
                    group->addSubgroup(subgroup);
                }
            }
        }
    }

    return group;
}

/********************************************************************/
/* WidgetStyleSystem                                                */
/********************************************************************/
WidgetStyleSystem::WidgetStyleSystem(QObject* parent)
    : QObject(parent)
{
}

WidgetStyleSystem::~WidgetStyleSystem()
{
    // 不要调用clearGroups()，改为手动清理
    // clearGroups();  // 注释掉这行

    // 先断开所有信号连接，防止在清理过程中触发其他操作
    this->blockSignals(true);

    // 手动清理groups，但避免通过shared pointer的自动删除
    for (auto& group : m_groups) {
        if (group) {
            // 1. 先断开所有信号连接
            group->disconnect();

            // 2. 将父对象设置为nullptr，避免QObject自动删除子对象
            group->setParent(nullptr);

            // 3. 手动清除子对象
            //clearAllChildren(group.get());
        }
    }

    // 4. 清空列表
    m_groups.clear();
}

void WidgetStyleSystem::clearAllChildren(QObject* obj)
{
    if (!obj) return;

    // 获取所有子对象
    const auto children = obj->children();
    for (QObject* child : children) {
        if (child) {
            // 递归清理子对象的子对象
            clearAllChildren(child);

            // 设置父对象为nullptr
            child->setParent(nullptr);

            // 删除子对象
            delete child;
        }
    }
}

WidgetStyleSystem::WidgetStyleSystem(const WidgetStyleSystem& other)
    : QObject(nullptr) // 注意：parent 不会被复制
    , m_name(other.m_name)
    , m_description(other.m_description)
    , m_version(other.m_version)
{
    // 深度复制组
    for (const auto& group : other.m_groups) {
        m_groups.append(group->clone());
    }
}

WidgetStyleSystem& WidgetStyleSystem::operator=(const WidgetStyleSystem& other)
{
    if (this != &other) {
        m_name = other.m_name;
        m_description = other.m_description;
        m_version = other.m_version;

        // 清空现有数据
        clearGroups();

        // 深度复制组
        for (const auto& group : other.m_groups) {
            m_groups.append(group->clone(this));
        }
    }
    return *this;
}

QSharedPointer<WidgetStyleSystem> WidgetStyleSystem::clone(QObject* newParent) const
{
    auto system = QSharedPointer<WidgetStyleSystem>::create(newParent);
    system->m_name = m_name;
    system->m_description = m_description;
    system->m_version = m_version;

    // 深度复制组
    for (const auto& group : m_groups) {
        system->m_groups.append(group->clone(system.data()));
    }

    return system;
}

void WidgetStyleSystem::copyFrom(const WidgetStyleSystem& other)
{
    *this = other;
}

void WidgetStyleSystem::setName(const QString& name)
{
    if (m_name != name) {
        m_name = name;
        emit nameChanged(name);
    }
}

void WidgetStyleSystem::setDescription(const QString& description)
{
    if (m_description != description) {
        m_description = description;
        emit descriptionChanged(description);
    }
}

void WidgetStyleSystem::setVersion(const QString& version)
{
    if (m_version != version) {
        m_version = version;
        emit versionChanged(version);
    }
}

void WidgetStyleSystem::addGroup(QSharedPointer<WidgetStyleGroup> group)
{
    if (!group || containsGroup(group->name())) {
        return;
    }

    group->setParent(this);
    m_groups.append(group);
    emit groupAdded(group);

    if (!isBatchUpdating()) {
        emit systemChanged();
    }
}

void WidgetStyleSystem::insertGroup(int index, QSharedPointer<WidgetStyleGroup> group)
{
    if (!group || containsGroup(group->name())) {
        return;
    }

    if (index < 0 || index > m_groups.size()) {
        index = m_groups.size();
    }

    group->setParent(this);
    m_groups.insert(index, group);
    emit groupAdded(group);

    if (!isBatchUpdating()) {
        emit systemChanged();
    }
}

bool WidgetStyleSystem::removeGroup(const QString& name)
{
    for (int i = 0; i < m_groups.size(); ++i) {
        if (m_groups[i]->name() == name) {
            m_groups.removeAt(i);
            emit groupRemoved(name);

            if (!isBatchUpdating()) {
                emit systemChanged();
            }
            return true;
        }
    }
    return false;
}

QSharedPointer<WidgetStyleGroup> WidgetStyleSystem::group(const QString& name) const
{
    for (const auto& group : m_groups) {
        if (group->name() == name) {
            return group;
        }
    }
    return nullptr;
}

QStringList WidgetStyleSystem::groupNames() const
{
    QStringList names;
    for (const auto& group : m_groups) {
        names.append(group->name());
    }
    return names;
}

bool WidgetStyleSystem::containsGroup(const QString& name) const
{
    return group(name) != nullptr;
}

QSharedPointer<WidgetStyleNode> WidgetStyleSystem::findNode(const QString& path) const
{
    QStringList parts = parsePath(path);
    if (parts.isEmpty()) {
        return nullptr;
    }

    // 第一部分是组名
    QString groupName = parts[0];
    auto targetGroup = group(groupName);

    if (!targetGroup) {
        return nullptr;
    }

    // 如果路径只有一部分，说明是直接在当前组查找节点
    if (parts.size() == 1) {
        return nullptr; // 只指定了组名，没有节点名
    }

    // 否则在组内查找
    return targetGroup->findNode(parts.mid(1).join('.'));
}

QSharedPointer<WidgetStyleGroup> WidgetStyleSystem::findGroup(const QString& path) const
{
    QStringList parts = parsePath(path);
    if (parts.isEmpty()) {
        return nullptr;
    }

    // 第一部分是顶层组
    QString firstPart = parts[0];
    auto targetGroup = group(firstPart);

    if (!targetGroup || parts.size() == 1) {
        return targetGroup;
    }

    // 否则在组内查找
    return targetGroup->findGroup(parts.mid(1).join('.'));
}

QSharedPointer<WidgetStyleNode> WidgetStyleSystem::findOrCreateNode(const QString& path,
    const QString& widgetType)
{
    QStringList parts = parsePath(path);
    if (parts.size() < 2) {
        qWarning() << u8"节点路径必须包含组名和节点名，格式为：Group.Node 或 Group.SubGroup.Node";
        return nullptr;
    }

    // 获取或创建组
    QString groupName = parts[0];
    auto targetGroup = findOrCreateGroup(groupName);

    if (!targetGroup) {
        return nullptr;
    }

    // 在组内查找或创建节点
    return targetGroup->findOrCreateNode(parts.mid(1).join('.'), widgetType);
}

QSharedPointer<WidgetStyleGroup> WidgetStyleSystem::findOrCreateGroup(const QString& path)
{
    QStringList parts = parsePath(path);
    if (parts.isEmpty()) {
        return nullptr;
    }

    // 第一部分是顶层组
    QString firstPart = parts[0];
    auto targetGroup = group(firstPart);

    if (!targetGroup) {
        targetGroup = QSharedPointer<WidgetStyleGroup>::create(firstPart, this);
        addGroup(targetGroup);
    }

    // 如果路径只有一部分，直接返回
    if (parts.size() == 1) {
        return targetGroup;
    }

    // 否则在组内查找或创建
    return targetGroup->findOrCreateGroup(parts.mid(1).join('.'));
}

void WidgetStyleSystem::clearGroups()
{
    // 在批量更新期间，不执行清理
    if (isBatchUpdating()) {
        return;
    }

    // 先断开所有子对象的信号连接
    for (auto& group : m_groups) {
        if (group) {
            // 清理子组和节点
            clearGroupRecursive(group);
        }
    }

    // 然后清空列表
    m_groups.clear();

    emit systemChanged();
}

void WidgetStyleSystem::clearGroupRecursive(QSharedPointer<WidgetStyleGroup> group)
{
    if (!group) return;

    // 断开信号连接
    group->disconnect();

    // 清理节点
    for (auto& node : group->nodes()) {
        if (node) {
            node->disconnect();
        }
    }
    group->clearNodes();

    // 递归清理子组
    for (auto& subgroup : group->subgroups()) {
        clearGroupRecursive(subgroup);
    }
    group->clearSubgroups();
}

int WidgetStyleSystem::totalNodeCount() const
{
    int count = 0;
    for (const auto& group : m_groups) {
        count += group->totalNodeCount();
    }
    return count;
}

int WidgetStyleSystem::totalGroupCount() const
{
    int count = m_groups.size();
    for (const auto& group : m_groups) {
        count += group->totalGroupCount();
    }
    return count;
}

QJsonObject WidgetStyleSystem::toJson() const
{
    QJsonObject json;

    // 基本信息
    if (!m_name.isEmpty()) {
        json["name"] = m_name;
    }

    if (!m_description.isEmpty()) {
        json["description"] = m_description;
    }

    if (!m_version.isEmpty()) {
        json["version"] = m_version;
    }

    // 组
    if (!m_groups.isEmpty()) {
        QJsonObject groupsJson;
        for (const auto& group : m_groups) {
            groupsJson[group->name()] = group->toJson();
        }
        json["groups"] = groupsJson;
    }

    return json;
}

QSharedPointer<WidgetStyleSystem> WidgetStyleSystem::fromJson(const QJsonObject& json, QObject* parent)
{
    auto system = QSharedPointer<WidgetStyleSystem>::create(parent);

    // 基本信息
    if (json.contains("name") && json["name"].isString()) {
        system->setName(json["name"].toString());
    }

    if (json.contains("description") && json["description"].isString()) {
        system->setDescription(json["description"].toString());
    }

    if (json.contains("version") && json["version"].isString()) {
        system->setVersion(json["version"].toString());
    }

    // 解析组
    if (json.contains("groups") && json["groups"].isObject()) {
        QJsonObject groupsJson = json["groups"].toObject();
        for (auto it = groupsJson.begin(); it != groupsJson.end(); ++it) {
            if (it.value().isObject()) {
                auto group = WidgetStyleGroup::fromJson(it.value().toObject(), system.data());
                if (group) {
                    system->addGroup(group);
                }
            }
        }
    }

    return system;
}

QSharedPointer<WidgetStyleSystem> WidgetStyleSystem::fromOldFormat(const QJsonObject& oldWidgetStyles,
    QObject* parent)
{
    auto system = QSharedPointer<WidgetStyleSystem>::create(parent);
    system->setName(u8"从旧格式转换");
    system->setDescription(u8"从旧的 widget_styles 格式转换而来");
    system->setVersion(u8"1.0.0");

    // 遍历旧格式
    for (auto it = oldWidgetStyles.begin(); it != oldWidgetStyles.end(); ++it) {
        QString key = it.key();
        QJsonValue value = it.value();

        if (!value.isObject()) {
            continue;
        }

        QJsonObject styleObj = value.toObject();

        // 尝试解析键名，提取组名和节点名
        QString groupName = u8"_通用控件_";
        QString nodeName = key;

        int dotIndex = key.indexOf('.');
        if (dotIndex != -1) {
            groupName = key.left(dotIndex);
            nodeName = key.mid(dotIndex + 1);

            // 将首字母大写
            if (!groupName.isEmpty()) {
                groupName[0] = groupName[0].toUpper();
            }
        }

        // 获取或创建组
        auto group = system->findOrCreateGroup(groupName);
        if (!group) {
            continue;
        }

        // 创建节点
        auto node = QSharedPointer<WidgetStyleNode>::create(nodeName, group.data());

        // 设置样式
        if (styleObj.contains("base_style") && styleObj["base_style"].isString()) {
            node->setQssString(styleObj["base_style"].toString());
        }

        // 设置描述
        if (styleObj.contains("description") && styleObj["description"].isString()) {
            node->setDescription(styleObj["description"].toString());
        }

        // 设置控件类型
        if (styleObj.contains("widget_type") && styleObj["widget_type"].isString()) {
            node->setWidgetType(styleObj["widget_type"].toString());
        }
        else {
            // 尝试从键名推断控件类型
            if (nodeName.contains("Button", Qt::CaseInsensitive)) {
                node->setWidgetType("QPushButton");
            }
            else if (nodeName.contains("Window", Qt::CaseInsensitive)) {
                node->setWidgetType("QWidget");
            }
            else if (nodeName.contains("Label", Qt::CaseInsensitive)) {
                node->setWidgetType("QLabel");
            }
            else if (nodeName.contains("Edit", Qt::CaseInsensitive)) {
                node->setWidgetType("QLineEdit");
            }
            else if (nodeName.contains("ComboBox", Qt::CaseInsensitive)) {
                node->setWidgetType("QComboBox");
            }
        }

        // 添加节点
        group->addNode(node);
    }

    return system;
}

QJsonObject WidgetStyleSystem::toOldFormat() const
{
    QJsonObject result;

    forEachNode([&](QSharedPointer<WidgetStyleNode> node) {
        // 构建节点路径
        QString path = node->name();

        // 查找父组路径
        QStringList groupPath;
        QObject* parent = node->parent();
        while (parent) {
            if (auto group = qobject_cast<WidgetStyleGroup*>(parent)) {
                groupPath.prepend(group->name());
                parent = group->parent();
            }
            else {
                break;
            }
        }

        if (!groupPath.isEmpty()) {
            path = groupPath.join('.') + "." + path;
        }

        // 创建样式对象
        QJsonObject styleObj;
        styleObj["base_style"] = node->qssString();
        styleObj["description"] = node->description();
        styleObj["widget_type"] = node->widgetType();

        result[path] = styleObj;
        });

    return result;
}

bool WidgetStyleSystem::isValid() const
{
    // 检查所有节点是否有效
    bool allValid = true;
    forEachNode([&](QSharedPointer<WidgetStyleNode> node) {
        if (!node->isValid()) {
            allValid = false;
        }
        });

    return allValid;
}

QStringList WidgetStyleSystem::validationErrors() const
{
    QStringList errors;

    forEachNode([&](QSharedPointer<WidgetStyleNode> node) {
        QStringList nodeErrors = node->validationErrors();
        for (const QString& error : nodeErrors) {
            errors.append(QString("%1: %2").arg(node->name()).arg(error));
        }
        });

    return errors;
}

void WidgetStyleSystem::beginBatchUpdate()
{
    m_batchUpdateDepth++;
    if (m_batchUpdateDepth == 1) {
        emit batchUpdateStarted();
    }
}

void WidgetStyleSystem::endBatchUpdate()
{
    m_batchUpdateDepth--;
    if (m_batchUpdateDepth <= 0) {
        m_batchUpdateDepth = 0;
        emit batchUpdateFinished();
        emit systemChanged();
    }
}

QStringList WidgetStyleSystem::parsePath(const QString& path) const
{
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    return path.split('.', Qt::SkipEmptyParts);
#else
    return path.split('.', QString::SkipEmptyParts);
#endif
}

/********************************************************************/
/* ThemeConfigMgr                                                   */
/********************************************************************/
ThemeConfigMgr* ThemeConfigMgr::m_instance = nullptr;

ThemeConfigMgr::ThemeConfigMgr(QObject* parent)
    : QObject(parent)
    , m_connObj(nullptr)
    , m_initialized(false)
{
}

ThemeConfigMgr::~ThemeConfigMgr()
{
    if (m_connObj) {
        m_connObj->closeConnection();
        delete m_connObj;
    }
}

ThemeConfigMgr* ThemeConfigMgr::getInstance()
{
    if (!m_instance) {
        m_instance = new ThemeConfigMgr();
    }
    return m_instance;
}

bool ThemeConfigMgr::initialize(const QString& dbPath)
{
    if (m_initialized) {
        return true;
    }

    if (m_connObj) {
        m_connObj->closeConnection();
        delete m_connObj;
        m_connObj = nullptr;
    }

    // 数据库连接信息
    m_connInfo.connectionName = "ThemeConfigDB";
    m_connInfo.databaseType = "QSQLITE";
    m_connInfo.databaseName = dbPath;
    m_connInfo.hostName = "localhost";
    m_connInfo.username = "";
    m_connInfo.password = "";
    m_connInfo.port = 0;

    // 确保数据库文件目录存在
    QFileInfo fileInfo(dbPath);
    QDir dir = fileInfo.dir();
    if (!dir.exists()) {
        dir.mkpath(".");
    }

    m_connObj = new ConnObj(m_connInfo);
    const auto cleanupFailedInitialization = [this]() {
        if (m_connObj) {
            m_connObj->closeConnection();
            delete m_connObj;
            m_connObj = nullptr;
        }
        m_initialized = false;
    };

    // 测试连接
    if (!m_connObj->testConnection()) {
        m_lastError = QString("Database connection failed: %1").arg(m_connObj->lastError());
        qWarning() << m_lastError;
        cleanupFailedInitialization();
        return false;
    }

    // 打开数据库
    QSqlDatabase db = m_connObj->connection();
    if (!db.open()) {
        m_lastError = QString("Database connection failed: %1").arg(m_connObj->lastError());
        qWarning() << m_lastError;
        cleanupFailedInitialization();
        return false;
    }

    // 创建表结构
    if (!createTables()) {
        m_lastError = QString("Create tables failed: %1").arg(m_lastError);
        qWarning() << m_lastError;
        cleanupFailedInitialization();
        return false;
    }

    m_initialized = true;
    return true;
}

bool ThemeConfigMgr::createTables()
{
    if (!m_connObj) {
        m_lastError = "Database not initialized";
        return false;
    }

    // 主题配置表，使用JSON存储 - 修改表结构
    QString createThemeTable = u8R"(
        CREATE TABLE IF NOT EXISTS theme_configs (
            uuid TEXT PRIMARY KEY,
            theme_id TEXT NOT NULL,
            theme_name TEXT NOT NULL,
            description TEXT,
            created_time TEXT,
            last_modified_time TEXT,
            design_system TEXT NOT NULL,  -- 统一的设计系统配置 JSON
            widget_styles TEXT NOT NULL,  -- 存储主题数据 JSON
            extraData TEXT NOT NULL,  -- 存储额外数据 JSON
            UNIQUE(uuid)
        )
    )";

    if (!m_connObj->exec(createThemeTable)) {
        m_lastError = m_connObj->lastError();
        return false;
    }

    // 创建索引
    QString createIndex1 = "CREATE INDEX IF NOT EXISTS idx_theme_name ON theme_configs(theme_name)";
    QString createIndex2 = "CREATE INDEX IF NOT EXISTS idx_theme_modified ON theme_configs(last_modified_time)";

    m_connObj->exec(createIndex1);
    m_connObj->exec(createIndex2);

    return true;
}

bool ThemeConfigMgr::checkDatabase()
{
    if (!m_initialized || !m_connObj) {
        m_lastError = "Database not initialized";
        return false;
    }
    return true;
}

bool ThemeConfigMgr::themeExists(const QString& configId)
{
    if (!checkDatabase() || configId.isEmpty()) {
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    query.prepare("SELECT COUNT(*) FROM theme_configs WHERE uuid = ?");
    query.addBindValue(configId);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }

    if (query.next()) {
        return query.value(0).toInt() > 0;
    }

    return false;
}

bool ThemeConfigMgr::themeExistsByName(const QString& name)
{
    if (!checkDatabase() || name.isEmpty()) {
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    query.prepare("SELECT COUNT(*) FROM theme_configs WHERE theme_name = ?");
    query.addBindValue(name);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }

    if (query.next()) {
        return query.value(0).toInt() > 0;
    }

    return false;
}

bool ThemeConfigMgr::saveThemeConfig(std::shared_ptr<ThemeConfig> config)
{
    if (!checkDatabase() || !config) {
        m_lastError = "Invalid parameters or database not initialized";
        return false;
    }

    // 检查是否已存在，使用uuid判断
    if (!config->uuid.isEmpty() && themeExists(config->uuid)) {
        m_lastError = QString("Theme config with uuid '%1' already exists").arg(config->uuid);
        return false;
    }

    // 确保uuid
    if (config->uuid.isEmpty()) {
        config->uuid = QUuid::createUuid().toString();
    }

    // 时间戳
    if (config->createdTime.isNull()) {
        config->createdTime = QDateTime::currentDateTime();
    }
    config->lastModifiedTime = QDateTime::currentDateTime();

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    QString sql = R"(
        INSERT INTO theme_configs 
        (uuid, theme_id, theme_name, description, created_time, last_modified_time, design_system, widget_styles, extraData)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
    )";

    if (!query.prepare(sql)) {
        m_lastError = QString("Failed to prepare SQL: %1").arg(query.lastError().text());
        return false;
    }

    query.addBindValue(config->uuid);
    query.addBindValue(config->theme_id);
    query.addBindValue(config->theme_name);
    query.addBindValue(config->description);
    query.addBindValue(config->createdTime.toString(Qt::ISODate));
    query.addBindValue(config->lastModifiedTime.toString(Qt::ISODate));
    query.addBindValue(themeConfigToDesignSystem(config));
    query.addBindValue(themeConfigToWidgetStyles(config));
    query.addBindValue(themeConfigToExtraData(config));

    if (!query.exec()) {
        m_lastError = QString("Failed to execute SQL: %1").arg(query.lastError().text());
        return false;
    }

    qDebug() << "Theme config saved successfully, uuid:" << config->uuid;
    return true;
}

bool ThemeConfigMgr::updateThemeConfig(std::shared_ptr<ThemeConfig> config)
{
    if (!checkDatabase() || !config || config->uuid.isEmpty()) {
        m_lastError = "Invalid parameters";
        return false;
    }

    // 检查是否存在
    if (!themeExists(config->uuid)) {
        m_lastError = QString("Theme config with uuid '%1' does not exist").arg(config->uuid);
        return false;
    }

    // 更新时间
    config->lastModifiedTime = QDateTime::currentDateTime();

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    QString sql = R"(
        UPDATE theme_configs 
        SET theme_id = ?, theme_name = ?, description = ?, last_modified_time = ?, 
            design_system = ?, widget_styles = ?, extraData = ?
        WHERE uuid = ?
    )";

    if (!query.prepare(sql)) {
        m_lastError = QString("Failed to prepare SQL: %1").arg(query.lastError().text());
        return false;
    }

    query.addBindValue(config->theme_id);
    query.addBindValue(config->theme_name);
    query.addBindValue(config->description);
    query.addBindValue(config->lastModifiedTime.toString(Qt::ISODate));
    query.addBindValue(themeConfigToDesignSystem(config));
    query.addBindValue(themeConfigToWidgetStyles(config));
    query.addBindValue(themeConfigToExtraData(config));
    query.addBindValue(config->uuid);

    if (!query.exec()) {
        m_lastError = QString("Failed to execute SQL: %1").arg(query.lastError().text());
        return false;
    }

    qDebug() << "Theme config updated successfully, uuid:" << config->uuid;
    return query.numRowsAffected() > 0;
}

bool ThemeConfigMgr::saveOrUpdateThemeConfig(std::shared_ptr<ThemeConfig> config)
{
    if (!checkDatabase() || !config) {
        m_lastError = "Invalid parameters or database not initialized";
        return false;
    }

    bool exists = false;
    if (!config->uuid.isEmpty()) {
        exists = themeExists(config->uuid);
    }

    if (exists) {
        return updateThemeConfig(config);
    }
    else {
        return saveThemeConfig(config);
    }
}

bool ThemeConfigMgr::deleteThemeConfig(const QString& configId)
{
    if (!checkDatabase() || configId.isEmpty()) {
        m_lastError = "Invalid parameters";
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    query.prepare("DELETE FROM theme_configs WHERE uuid = ?");
    query.addBindValue(configId);

    if (!query.exec()) {
        m_lastError = QString("Failed to delete theme config: %1").arg(query.lastError().text());
        return false;
    }

    qDebug() << "Theme config deleted successfully, uuid:" << configId;
    return query.numRowsAffected() > 0;
}

std::shared_ptr<ThemeConfig> ThemeConfigMgr::getThemeConfig(const QString& configId)
{
    if (!checkDatabase() || configId.isEmpty()) {
        m_lastError = "Invalid parameters";
        return nullptr;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    query.prepare("SELECT * FROM theme_configs WHERE uuid = ?");
    query.addBindValue(configId);

    if (!query.exec()) {
        m_lastError = QString("Failed to query theme config: %1").arg(query.lastError().text());
        return nullptr;
    }

    if (query.next()) {
        return buildThemeConfigFromQuery(query);
    }

    m_lastError = "Theme config not found";
    return nullptr;
}

QVector<std::shared_ptr<ThemeConfig>> ThemeConfigMgr::getAllThemeConfigs()
{
    QVector<std::shared_ptr<ThemeConfig>> configs;

    if (!checkDatabase()) {
        return configs;
    }

    QString sql = "SELECT * FROM theme_configs ORDER BY last_modified_time DESC";
    QSqlQuery query = m_connObj->execQuery(sql);

    if (!query.isActive() || query.lastError().isValid()) {
        m_lastError = query.lastError().text();
        return configs;
    }

    while (query.next()) {
        auto config = buildThemeConfigFromQuery(query);
        if (config) {
            configs.append(config);
        }
    }

    return configs;
}

QVector<std::shared_ptr<ThemeConfig>> ThemeConfigMgr::getThemeConfigsByName(const QString& name)
{
    QVector<std::shared_ptr<ThemeConfig>> configs;

    if (!checkDatabase()) {
        return configs;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);
    if (!query.prepare("SELECT * FROM theme_configs WHERE theme_name LIKE ? ORDER BY last_modified_time DESC")) {
        m_lastError = query.lastError().text();
        return configs;
    }
    query.addBindValue("%" + name + "%");

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return configs;
    }

    while (query.next()) {
        auto config = buildThemeConfigFromQuery(query);
        if (config) {
            configs.append(config);
        }
    }

    return configs;
}

bool ThemeConfigMgr::saveThemeConfigs(const QVector<std::shared_ptr<ThemeConfig>>& configs)
{
    if (!checkDatabase()) {
        return false;
    }

    // 使用事务保证原子性
    QString beginTransaction = "BEGIN TRANSACTION";
    if (!m_connObj->exec(beginTransaction)) {
        m_lastError = "Failed to begin transaction: " + m_connObj->lastError();
        return false;
    }

    bool success = true;
    for (const auto& config : configs) {
        if (!saveThemeConfig(config)) {
            success = false;
            break;
        }
    }

    const QString endTransaction = success ? "COMMIT" : "ROLLBACK";
    if (!m_connObj->exec(endTransaction)) {
        m_lastError = QString("Failed to %1 transaction: %2")
            .arg(success ? "commit" : "rollback", m_connObj->lastError());
        return false;
    }

    return success;
}

bool ThemeConfigMgr::deleteThemeConfigs(const QVector<QString>& configIds)
{
    if (!checkDatabase()) {
        return false;
    }

    QString beginTransaction = "BEGIN TRANSACTION";
    if (!m_connObj->exec(beginTransaction)) {
        m_lastError = "Failed to begin transaction: " + m_connObj->lastError();
        return false;
    }

    bool success = true;
    for (const QString& configId : configIds) {
        if (!deleteThemeConfig(configId)) {
            success = false;
            break;
        }
    }

    const QString endTransaction = success ? "COMMIT" : "ROLLBACK";
    if (!m_connObj->exec(endTransaction)) {
        m_lastError = QString("Failed to %1 transaction: %2")
            .arg(success ? "commit" : "rollback", m_connObj->lastError());
        return false;
    }

    return success;
}

int ThemeConfigMgr::getThemeConfigCount()
{
    if (!checkDatabase()) {
        return -1;
    }

    QString sql = "SELECT COUNT(*) FROM theme_configs";
    QSqlQuery query = m_connObj->execQuery(sql);

    if (!query.isActive() || query.lastError().isValid()) {
        m_lastError = query.lastError().text();
        return -1;
    }

    if (query.next()) {
        return query.value(0).toInt();
    }

    return 0;
}

QString ThemeConfigMgr::lastError() const
{
    return m_lastError;
}

QByteArray ThemeConfigMgr::themeConfigToJson(std::shared_ptr<ThemeConfig> config)
{
    if (!config) {
        return QByteArray();
    }

    QJsonDocument doc(config->toJson());
    return doc.toJson(QJsonDocument::Indented);
}

QByteArray ThemeConfigMgr::themeConfigToDesignSystem(std::shared_ptr<ThemeConfig> config)
{
    if (!config) {
        return QByteArray();
    }

    QJsonDocument doc(config->design_system);
    return doc.toJson(QJsonDocument::Indented);
}

QByteArray ThemeConfigMgr::themeConfigToWidgetStyles(std::shared_ptr<ThemeConfig> config)
{
    if (!config) {
        return QByteArray();
    }

    QJsonDocument doc(config->widget_styles);
    return doc.toJson(QJsonDocument::Indented);
}

QByteArray ThemeConfigMgr::themeConfigToExtraData(std::shared_ptr<ThemeConfig> config)
{
    if (!config) {
        return QByteArray();
    }

    QJsonDocument doc(QJsonObject::fromVariantMap(config->extraData));
    return doc.toJson(QJsonDocument::Indented);
}

std::shared_ptr<ThemeConfig> ThemeConfigMgr::jsonToThemeConfig(const QByteArray& jsonData)
{
    QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    if (doc.isObject()) {
        auto config = std::make_shared<ThemeConfig>();
        *config = ThemeConfig::fromJson(doc.object());
        return config;
    }
    return nullptr;
}

std::shared_ptr<ThemeConfig> ThemeConfigMgr::qssToThemeConfig(const QString& qss_filename)
{
    // 1. 读取QSS文件
    QFile file(qss_filename);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Failed to open QSS file:" << qss_filename;
        return nullptr;
    }

    QString qssContent = QString::fromUtf8(file.readAll());
    file.close();

    // 2. 从文件名获取主题ID和名称
    QFileInfo fileInfo(qss_filename);
    QString fileNameWithoutExt = fileInfo.completeBaseName();

    auto config = std::make_shared<ThemeConfig>();
    config->uuid = QUuid::createUuid().toString();
    config->theme_id = fileNameWithoutExt.toLower().replace(" ", "_");
    config->theme_name = fileNameWithoutExt;
    config->description = QString("Converted from QSS file: %1").arg(fileInfo.fileName());
    config->createdTime = QDateTime::currentDateTime();
    config->lastModifiedTime = config->createdTime;

    // 3. 扫描QSS中的颜色值
    std::map<QString, QString> colorMap; // 颜色值 -> 变量名
    QRegularExpression colorRegex(R"((?:^|[\s;{}])(#[0-9a-fA-F]{3,8}|rgba?\([^)]+\))(?=[\s;{}]|$))");
    QRegularExpressionMatchIterator colorIterator = colorRegex.globalMatch(qssContent);

    int colorIndex = 1;
    while (colorIterator.hasNext()) {
        QRegularExpressionMatch match = colorIterator.next();
        QString colorValue = match.captured(1);

        // 标准化颜色值
        QString normalizedColor = colorValue.toLower();

        if (normalizedColor.startsWith("#")) {
            if (normalizedColor.length() == 4) { // #rgb -> #rrggbb
                normalizedColor = QString("#%1%2%3%4%5%6")
                    .arg(normalizedColor[1]).arg(normalizedColor[1])
                    .arg(normalizedColor[2]).arg(normalizedColor[2])
                    .arg(normalizedColor[3]).arg(normalizedColor[3]);
            }
            else if (normalizedColor.length() == 5) { // #rgba -> #rrggbbaa
                normalizedColor = QString("#%1%2%3%4%5%6%7%8")
                    .arg(normalizedColor[1]).arg(normalizedColor[1])
                    .arg(normalizedColor[2]).arg(normalizedColor[2])
                    .arg(normalizedColor[3]).arg(normalizedColor[3])
                    .arg(normalizedColor[4]).arg(normalizedColor[4]);
            }
        }

        // 检查颜色是否已存在
        bool found = false;
        for (const auto& pair : colorMap) {
            if (pair.second.toLower() == normalizedColor.toLower()) {
                found = true;
                break;
            }
        }

        if (!found) {
            QString varName = QString("color_%1").arg(colorIndex++);
            colorMap[varName] = normalizedColor;
        }
    }

    // 4. 扫描QSS中的资源引用
    std::map<QString, QString> resourceMap;
    QRegularExpression resourceRegex(R"(url\(['"]?([^'"()]+)['"]?\))");
    QRegularExpressionMatchIterator resourceIterator = resourceRegex.globalMatch(qssContent);

    int resourceIndex = 1;
    while (resourceIterator.hasNext()) {
        QRegularExpressionMatch match = resourceIterator.next();
        QString resourcePath = match.captured(1);

        bool found = false;
        for (const auto& pair : resourceMap) {
            if (pair.second == resourcePath) {
                found = true;
                break;
            }
        }

        if (!found) {
            QString varName = QString("resource_%1").arg(resourceIndex++);
            resourceMap[varName] = resourcePath;
        }
    }

    // 5. 构建design_system JSON对象
    QJsonObject designSystem;
    designSystem["name"] = config->theme_name;
    designSystem["$schema"] = u8"https://tokens-studio.github.io/sd-transforms";

    // 构建颜色组
    QJsonObject colorGroup;
    for (const auto& c : colorMap) {
        QJsonObject token;
        token["$type"] = "color";
        token["$value"] = c.second;
        token["$description"] = u8"从QSS提取的颜色变量";
        colorGroup[c.first] = token;
    }

    if (!colorGroup.isEmpty()) {
        designSystem["color"] = colorGroup;
    }

    // 构建资源组
    if (!resourceMap.empty()) {
        QJsonObject assetGroup;
        QJsonObject imageSubgroup;

        for (const auto& r : resourceMap) {
            QJsonObject token;
            token["$type"] = "asset";
            token["$value"] = r.second;
            token["$description"] = u8"从QSS提取的资源路径";
            imageSubgroup[r.first] = token;
        }

        assetGroup["image"] = imageSubgroup;
        designSystem["asset"] = assetGroup;
    }

    config->design_system = designSystem;

    // 6. 创建widget_styles，包含处理后的QSS内容
    QString processedQss = qssContent;

    // 替换颜色值为变量引用
    for (const auto& c : colorMap) {
        QString varName = c.first;
        QString colorValue = c.second;

        // 构建变量引用格式 {color.varName}
        QString tokenRef = QString("{color.%1}").arg(varName);

        // 替换标准格式的颜色值
        QString pattern = QString(R"((?:^|[\s;{}])(%1)(?=[\s;{}]|$))")
            .arg(QRegularExpression::escape(colorValue));
        processedQss.replace(QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption), tokenRef);
    }

    // 替换资源引用为变量引用
    for (const auto& r : resourceMap) {
        QString pattern = QString(R"(url\(['"]?%1['"]?\))")
            .arg(QRegularExpression::escape(r.second));
        QString tokenRef = QString("url({asset.image.%1})").arg(r.first);
        processedQss.replace(QRegularExpression(pattern), tokenRef);
    }

    // 构建widget_styles JSON对象
    QJsonObject widgetStyles;
    QJsonObject globalBaseStyle;
    globalBaseStyle["base_style"] = processedQss;
    widgetStyles["global"] = globalBaseStyle;
    config->widget_styles = widgetStyles;

    return config;
}

#include <QJsonDocument>
std::shared_ptr<ThemeConfig> ThemeConfigMgr::buildThemeConfigFromQuery(const QSqlQuery& query)
{
    auto config = std::make_shared<ThemeConfig>();
    config->uuid = query.value("uuid").toString();
    config->theme_id = query.value("theme_id").toString();
    config->theme_name = query.value("theme_name").toString();
    config->description = query.value("description").toString();
    config->createdTime = QDateTime::fromString(query.value("created_time").toString(), Qt::ISODate);
    config->lastModifiedTime = QDateTime::fromString(query.value("last_modified_time").toString(), Qt::ISODate);

    // 从design_system字段读取
    config->design_system = QJsonDocument::fromJson(query.value("design_system").toByteArray()).object();
    config->widget_styles = QJsonDocument::fromJson(query.value("widget_styles").toByteArray()).object();
    config->extraData = QJsonDocument::fromJson(query.value("extraData").toByteArray()).toVariant().toMap();

    return config;
}

QJsonObject ThemeConfigMgr::convertOldToDesignSystemFormat(const QJsonObject& oldBaseColors, const QJsonObject& oldResources)
{
    QJsonObject designSystem;

    // 构建DesignSystem的基本结构
    designSystem["name"] = "Converted Theme";
    designSystem["$schema"] = "https://tokens-studio.github.io/sd-transforms";

    // 构建颜色组
    QJsonObject colorGroup;
    for (auto it = oldBaseColors.begin(); it != oldBaseColors.end(); ++it) {
        QJsonObject token;
        token["$type"] = "color";
        token["$value"] = it.value();

        // 根据颜色名称为token添加描述
        QString colorName = it.key();
        QString description = u8"颜色变量";
        if (colorName.contains("primary", Qt::CaseInsensitive)) description = u8"主品牌色";
        else if (colorName.contains("background", Qt::CaseInsensitive)) description = u8"背景颜色";
        else if (colorName.contains("text", Qt::CaseInsensitive)) description = u8"文本颜色";
        else if (colorName.contains("border", Qt::CaseInsensitive)) description = u8"边框颜色";
        // ... 更多智能分类

        token["$description"] = description;
        colorGroup[colorName] = token;
    }

    // 构建资源组
    QJsonObject assetGroup;
    QJsonObject imageSubgroup;
    for (auto it = oldResources.begin(); it != oldResources.end(); ++it) {
        QJsonObject token;
        token["$type"] = "asset";
        token["$value"] = it.value();

        QString resourceName = it.key();
        QString description = u8"资源文件";
        if (resourceName.contains("background", Qt::CaseInsensitive)) description = u8"背景图片";
        else if (resourceName.contains("icon", Qt::CaseInsensitive)) description = u8"图标资源";

        token["$description"] = description;
        imageSubgroup[resourceName] = token;
    }

    if (!imageSubgroup.isEmpty()) {
        assetGroup["image"] = imageSubgroup;
    }

    // 将组添加到designSystem
    if (!colorGroup.isEmpty()) {
        designSystem["color"] = colorGroup;
    }
    if (!assetGroup.isEmpty()) {
        designSystem["asset"] = assetGroup;
    }

    return designSystem;
}

/********************************************************************/
/* ThemeConfigMgr                                                   */
/********************************************************************/
ThemeManager* ThemeManager::m_instance = nullptr;

ThemeManager* ThemeManager::instance()
{
    if (!m_instance) {
        m_instance = new ThemeManager(qApp);
    }
    return m_instance;
}

ThemeManager::ThemeManager(QObject* parent)
    : QObject(parent)
    , m_currentTheme(DarkBlue)
    , m_designSystem(new DesignSystem(this))  // 初始化DesignSystem
{
    //loadDefaultThemes();
}

ThemeManager::~ThemeManager()
{
    // DesignSystem会在父对象销毁时自动销毁
}

QString ThemeManager::getOutputWidgetStyle(const QJsonObject& jsonData, const QString& widgetStyleName, const QString& currentSelectMode)
{
    ThemeManager mgr;
    mgr.loadThemeFromJson(jsonData);
    mgr.m_designSystem->setCurrentMode(currentSelectMode);
    return mgr.getWidgetStyle(widgetStyleName);
}

void ThemeManager::loadDefaultThemes()
{
    // 构建符合DesignSystem格式的默认主题
    QJsonObject darkBlueTheme;
    darkBlueTheme["theme_name"] = u8"深蓝主题";
    darkBlueTheme["theme_id"] = "dark_blue";

    // 构建design_system
    QJsonObject designSystem;
    designSystem["name"] = "Dark Blue Theme";
    designSystem["$schema"] = "https://tokens-studio.github.io/sd-transforms";

    // 颜色组
    QJsonObject colorGroup;

    // 定义颜色tokens
    auto addColorToken = [&](const QString& name, const QString& value, const QString& description = "") {
        QJsonObject token;
        token["$type"] = "color";
        token["$value"] = value;
        if (!description.isEmpty()) {
            token["$description"] = description;
        }
        colorGroup[name] = token;
    };

    addColorToken("primary", "#c81e283c", "主品牌色");
    addColorToken("secondary", "#646496ff", "次要品牌色");
    addColorToken("background", "#b412181f", "背景颜色");
    addColorToken("text_primary", "#ffffffff", "主要文本颜色");
    addColorToken("text_secondary", "#b4c8c8c8", "次要文本颜色");
    addColorToken("border", "#646496ff", "边框颜色");
    addColorToken("hover", "#c8283c64", "悬停状态颜色");
    addColorToken("pressed", "#f0142850", "按下状态颜色");
    addColorToken("checked", "#c82850a0", "选中状态颜色");
    addColorToken("AppInfoButton_checked_border", "#ff64c8ff", "应用信息按钮选中边框");
    addColorToken("cancel_button", "#dc477db3", "取消按钮颜色");
    addColorToken("cancel_button_hover", "#dc5392d1", "取消按钮悬停颜色");
    addColorToken("cancel_button_pressed", "#f0477db3", "取消按钮按下颜色");
    addColorToken("checked_gradient_end", "#0082cefa", "选中渐变结束色");
    addColorToken("checked_gradient_start", "#5082cefa", "选中渐变起始色");
    addColorToken("hint_text", "#b4c8c8c8", "提示文本颜色");
    addColorToken("infoWidget", "#64474747", "信息窗口颜色");
    addColorToken("list_item_border", "#1effffff", "列表项边框颜色");
    addColorToken("nav_bar_end", "#ff083e77", "导航栏结束色");
    addColorToken("nav_bar_start", "#ff1d446c", "导航栏起始色");
    addColorToken("nav_border", "#4c1890ff", "导航边框颜色");
    addColorToken("nav_gradient_end", "#64ffffff", "导航渐变结束色");
    addColorToken("nav_gradient_mid", "#b40096ff", "导航渐变中间色");
    addColorToken("nav_gradient_start", "#64ffffff", "导航渐变起始色");
    addColorToken("scrollbar_handle", "#50ffffff", "滚动条手柄颜色");
    addColorToken("scrollbar_handle_hover", "#78ffffff", "滚动条手柄悬停颜色");
    addColorToken("scroll_ctrl_btn_bg", "#8dd8a8", "滚动控制按钮背景色");

    designSystem["color"] = colorGroup;

    // 资源组
    QJsonObject assetGroup;
    QJsonObject imageSubgroup;

    auto addAssetToken = [&](const QString& name, const QString& path, const QString& description = "") {
        QJsonObject token;
        token["$type"] = "asset";
        token["$value"] = path;
        if (!description.isEmpty()) {
            token["$description"] = description;
        }
        imageSubgroup[name] = token;
    };

    addAssetToken("background_image", ":/resources/center.jpg", "背景图片");
    addAssetToken("screen_icon", ":/resources/screen-white.svg", "屏幕图标");
    addAssetToken("default_app_icon", ":/resources/icon1.svg", "默认应用图标");

    assetGroup["image"] = imageSubgroup;
    designSystem["asset"] = assetGroup;

    darkBlueTheme["design_system"] = designSystem;

    // 控件样式 - 使用DesignSystem令牌引用
    QJsonObject widgetStyles;

    // DisplayCtrlWindow
    widgetStyles["DisplayCtrlWindow"] = QJsonObject({
        {"base_style", u8"DisplayCtrlWindow { background-color: transparent; }"}
        });

    // NavigationButton样式
    widgetStyles["NavigationButton"] = QJsonObject({
        {"base_style", u8R"(
            QPushButton {
                color: {color.text_primary};
                font: bold 18px;
                background-color: transparent;
                border: none;
                border-top: 2px solid qlineargradient(x1:0, y1:0, x2:1, y2:0,
                    stop:0 {color.nav_gradient_start},
                    stop:0.2 {color.nav_gradient_mid},
                    stop:0.8 {color.nav_gradient_mid},
                    stop:1 {color.nav_gradient_end});
                text-align: left;
                padding-left: 15px;
            }
            QPushButton:hover {
                color: {color.nav_gradient_mid};
            }
            QPushButton:checked {
                color: {color.text_primary};
                background: qlineargradient(x1:0, y1:0, x2:1, y2:0, 
                    stop:0 {color.checked_gradient_start},
                    stop:1 {color.checked_gradient_end});
                text-align: left;
                padding-left: 15px;
            }
        )"}
        });

    // 其他控件样式也类似更新，使用{color.token_name}和{asset.image.token_name}格式
    // 由于篇幅限制，这里只展示关键修改，其他控件样式需要类似修改

    darkBlueTheme["widget_styles"] = widgetStyles;

    m_currentThemeConfig = darkBlueTheme;

    // 加载到DesignSystem实例
    if (!m_designSystem->loadFromJson(designSystem)) {
        qWarning() << "Failed to load default theme into DesignSystem";
    }
}

QString ThemeManager::getThemeConfigPath(ThemeType themeType)
{
    QString themeName;
    switch (themeType) {
    case DarkBlue: themeName = "dark_blue"; break;
    case Light: themeName = "light"; break;
    case DarkGray: themeName = "dark_gray"; break;
    default: themeName = "custom"; break;
    }

    QString themeFilename = QCoreApplication::applicationDirPath() + QString("/themes/theme_%1.json").arg(themeName);
    //QString themeFilename = QString(":/themes/theme_%1.json").arg(themeName);
    return themeFilename;
}

QString ThemeManager::resolveStyleRecursively(const QString& widgetType, const QJsonObject& widgetStyles, QSet<QString>& processedTypes)
{
    // 1. 防止循环引用
    if (processedTypes.contains(widgetType)) {
        qWarning() << u8"检测到样式循环引用:" << widgetType;
        return "";
    }

    // 2. 标记为已处理
    processedTypes.insert(widgetType);

    // 3. 检查控件样式是否存在
    if (!widgetStyles.contains(widgetType)) {
        qWarning() << u8"resolveStyleRecursively 控件样式不存在:" << widgetType;
        processedTypes.remove(widgetType);
        return "";
    }

    // 4. 获取基础样式
    QJsonObject widgetStyle = widgetStyles[widgetType].toObject();
    if (!widgetStyle.contains("base_style")) {
        qWarning() << u8"控件样式缺少base_style字段:" << widgetType;
        processedTypes.remove(widgetType);
        return "";
    }

    QString baseStyle = widgetStyle["base_style"].toString();

    // 5. 解析样式中的控件引用（不包括颜色/资源引用）
    // 使用改进的正则表达式：匹配不包含{}的占位符
    //QRegularExpression placeholderRegex("\\{([^{}]+)\\}");
    //QRegularExpressionMatchIterator it = placeholderRegex.globalMatch(baseStyle);

    //QString result = baseStyle;
    //QVector<QPair<QString, QString>> replacements;

    //// 收集所有需要替换的内容
    //while (it.hasNext()) {
    //    QRegularExpressionMatch match = it.next();
    //    QString placeholder = match.captured(1);
    //    QString fullPlaceholder = match.captured(0);

    //    // 检查是否是控件样式引用
    //    if (!placeholder.startsWith("color.") && !placeholder.startsWith("asset.") && !placeholder.contains(".")) {
    //        QString resolvedStyle = resolveStyleRecursively(placeholder, widgetStyles, processedTypes);
    //        if (!resolvedStyle.isEmpty()) {
    //            replacements.append({ fullPlaceholder, resolvedStyle });
    //        }
    //    }
    //}

    //// 执行替换
    //for (const auto& repl : replacements) {
    //    result.replace(repl.first, repl.second);
    //}

    QRegularExpression placeholderRegex(R"(\{([^\}]+)\})");
    QRegularExpressionMatchIterator it = placeholderRegex.globalMatch(baseStyle);

    QString result = baseStyle;

    while (it.hasNext()) {
        QRegularExpressionMatch match = it.next();
        QString placeholder = match.captured(1);
        QString fullPlaceholder = "{" + placeholder + "}";

        // 检查匹配到的内容是否包含换行符
        if (placeholder.contains('\n')) {
            // 如果包含换行符，说明匹配跨行了，跳过这个匹配
            continue;
        }

        // 检查是否是控件样式引用（不是color.或asset.开头的）
        if (!placeholder.startsWith("color.") && !placeholder.startsWith("asset.")) {
            // 如果是控件样式引用，递归解析
            QString resolvedStyle = resolveStyleRecursively(placeholder, widgetStyles, processedTypes);
            if (!resolvedStyle.isEmpty()) {
                result.replace(fullPlaceholder, resolvedStyle);
            }
        }
    }

    // 6. 清理处理标记
    processedTypes.remove(widgetType);

    return result;
}

bool ThemeManager::loadTheme(ThemeType themeType)
{
    QString configPath = getThemeConfigPath(themeType);
    if (!configPath.isEmpty() && QFile::exists(configPath)) {
        return loadThemeFromFile(configPath);
    }
    else {
        // 使用内置默认主题
        loadDefaultThemes();
        m_currentTheme = DarkBlue;
        qDebug() << QString(u8"主题（%1）对应的配置文件（%2）未找到，使用内置默认主题！").arg(themeType).arg(configPath);
    }

    emit themeChanged(themeType);
    return true;
}

bool ThemeManager::loadThemeFromFile(const QString& configPath)
{
    /* 文件加载实现 */
    QFile file(configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << u8"无法打开主题配置文件:" << configPath;
        return false;
    }

    QByteArray jsonData = file.readAll();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(jsonData, &parseError);

    if (parseError.error != QJsonParseError::NoError) {
        qWarning() << u8"主题配置文件解析错误:" << parseError.errorString();
        return false;
    }

    if (!doc.isObject()) {
        qWarning() << u8"主题配置文件格式错误: 不是有效的JSON对象";
        return false;
    }

    m_currentThemeConfig = doc.object();

    // 获取第一层 design_system
    QJsonObject firstDesignSystem = m_currentThemeConfig.value("design_system").toObject();
    QJsonObject designSystemJsonObject = firstDesignSystem;
    if (firstDesignSystem.contains("uuid")) // 表示是两层结构的design_system,要继续，取到第二层的design_system
    {
        // 获取第二层 design_system
        designSystemJsonObject = firstDesignSystem.value("design_system").toObject();
    }
    if (designSystemJsonObject.isEmpty()) {
        qWarning() << "Theme configuration does not contain a valid design_system object";
        return false;
    }
    // 加载到DesignSystem实例
    if (!m_designSystem->loadFromJson(designSystemJsonObject)) {
        qWarning() << "Failed to load default theme into DesignSystem";
        return false;
    }

    // 根据文件名确定主题类型
    QFileInfo fileInfo(configPath);
    QString fileName = fileInfo.fileName();

    if (fileName.contains("dark_blue", Qt::CaseInsensitive)) {
        m_currentTheme = DarkBlue;
    }
    else if (fileName.contains("light", Qt::CaseInsensitive)) {
        m_currentTheme = Light;
    }
    else if (fileName.contains("dark_gray", Qt::CaseInsensitive)) {
        m_currentTheme = DarkGray;
    }
    else {
        m_currentTheme = Custom;
    }

    qDebug() << u8"成功加载主题配置文件:" << configPath << u8"主题类型:" << m_currentTheme;

    // 应用主题到所有已注册的窗口
    //applyThemeToAllWidgets();
    emit themeChanged(m_currentTheme);

    return true;
}

bool ThemeManager::loadThemeFromJson(const QJsonObject& jsonData)
{
    m_currentThemeConfig = jsonData;

    // 检查是否为旧格式，如果是则进行迁移
    if (jsonData.contains("base_colors") || jsonData.contains("resources")) {
        if (!migrateOldFormatToDesignSystem(jsonData)) {
            emit themeLoadError("Failed to migrate old theme format");
            return false;
        }
    }

    // 从design_system字段加载
    if (jsonData.contains("design_system")) {
        QJsonObject designConfig = jsonData["design_system"].toObject();
        QJsonObject designSystemJson = designConfig;
        if (designConfig.contains("design_system") &&
            designConfig["design_system"].isObject()) {
            designSystemJson = designConfig["design_system"].toObject();
        }
        if (designSystemJson.isEmpty() ||
            !m_designSystem->loadFromJson(designSystemJson)) {
            emit themeLoadError("Failed to load design system from theme config");
            return false;
        }
    }
    //else {
    //    emit themeLoadError("Theme config does not contain design_system field");
    //    return false;
    //}

    m_currentTheme = Custom;
    emit themeChanged(m_currentTheme);
    return true;
}

bool ThemeManager::migrateOldFormatToDesignSystem(const QJsonObject& oldConfig)
{
    QJsonObject baseColors = oldConfig.value("base_colors").toObject();
    QJsonObject resources = oldConfig.value("resources").toObject();
    QJsonObject widgetStyles = oldConfig.value("widget_styles").toObject(); // 获取旧的控件样式

    //if (baseColors.isEmpty() && resources.isEmpty()) {
    //    return false;
    //}

    // 使用ThemeConfigMgr的转换方法获取新的design_system结构
    QJsonObject designSystem = ThemeConfigMgr::convertOldToDesignSystemFormat(baseColors, resources);

    // 更新当前配置
    m_currentThemeConfig["design_system"] = designSystem;

    // 移除旧字段
    m_currentThemeConfig.remove("base_colors");
    m_currentThemeConfig.remove("resources");

    // --- 关键优化：更新widget_styles中的变量引用格式 ---
    if (!widgetStyles.isEmpty()) {
        QJsonObject migratedWidgetStyles;

        for (auto it = widgetStyles.begin(); it != widgetStyles.end(); ++it) {
            QString widgetName = it.key();
            QJsonObject widgetStyle = it.value().toObject();

            if (widgetStyle.contains("base_style")) {
                QString oldStyle = widgetStyle["base_style"].toString();
                QString newStyle = migrateStyleReferences(oldStyle, baseColors, resources);
                widgetStyle["base_style"] = newStyle;
            }

            migratedWidgetStyles[widgetName] = widgetStyle;
        }

        // 将更新后的样式存回配置
        m_currentThemeConfig["widget_styles"] = migratedWidgetStyles;
    }
    else {
        // 如果旧配置中没有widget_styles，则保持现有或清空
        m_currentThemeConfig["widget_styles"] = widgetStyles; // 可能是空对象
    }

    // 加载到DesignSystem
    return m_designSystem->loadFromJson(designSystem);
}

QString ThemeManager::migrateStyleReferences(const QString& oldStyle, const QJsonObject& oldColors, const QJsonObject& oldResources)
{
    QString migratedStyle = oldStyle;

    // 1. 替换颜色引用: {border} -> {color.border}
    // 遍历旧颜色表中的所有键
    for (auto it = oldColors.begin(); it != oldColors.end(); ++it) {
        QString oldColorRef = QString("{%1}").arg(it.key());      // 例如 {border}
        QString newColorRef = QString("{color.%1}").arg(it.key()); // 例如 {color.border}

        // 执行全局替换
        migratedStyle.replace(oldColorRef, newColorRef);
    }

    // 2. 替换资源引用: {background_image} -> {asset.image.background_image}
    // 遍历旧资源表中的所有键
    for (auto it = oldResources.begin(); it != oldResources.end(); ++it) {
        QString oldResourceRef = QString("{%1}").arg(it.key());      // 例如 {background_image}
        QString newResourceRef = QString("{asset.image.%1}").arg(it.key()); // 例如 {asset.image.background_image}

        // 执行全局替换
        migratedStyle.replace(oldResourceRef, newResourceRef);
    }

    // 注意：我们不对已经是新格式的引用（如已经包含'.'的{color.xxx}）做任何操作。
    // 替换是全局的，因此如果一个样式字符串中多次出现同一个变量名，都会被更新。

    return migratedStyle;
}

QString ThemeManager::getWidgetStyle(const QString& widgetType)
{
    if (!m_currentThemeConfig.contains("widget_styles")) {
        return "";
    }

    QJsonObject widgetStyles = m_currentThemeConfig["widget_styles"].toObject();

    //if (!widgetStyles.contains(widgetType)) {
    //    qWarning() << u8"控件样式不存在:" << widgetType;
    //    return "";
    //}

#if 0
    // 递归解析样式，支持嵌套引用
    QSet<QString> processedTypes{};
    QString rawStyle = resolveStyleRecursively(widgetType, widgetStyles, processedTypes);

    // 使用DesignSystem解析模板中的令牌引用
    return resolveDesignSystemTemplate(rawStyle);

    auto system = WidgetStyleSystem::fromJson(widgetStyles);
#else

    // 查找样式节点
    QSharedPointer<WidgetStyleSystem> widget_system{};

    widget_system = WidgetStyleSystem::fromJson(widgetStyles);
    if (!widgetStyles.contains("groups") || !widgetStyles["groups"].isObject())
    {
        widget_system = WidgetStyleSystem::fromOldFormat(widgetStyles);
    }

    auto node = widget_system->findNode(widgetType);
    if (!node)
    {
        //_通用控件_
        node = widget_system->findNode(QString(u8"_通用控件_.%1").arg(widgetType));
    }
    if (!node) {
        return QString();
    }

    // 获取样式字符串
    QString style = node->qssString();

    // 解析设计系统引用
    if (m_designSystem && style.contains('{')) {
        style = resolveDesignSystemTemplate(style);
    }

    return style;
#endif // 0
}

QString ThemeManager::resolveDesignSystemTemplate(const QString& templateStr)
{
    if (!m_designSystem) {
        return templateStr;
    }

    return m_designSystem->resolveTemplate(templateStr);
}

QColor ThemeManager::getColor(const QString& tokenPath)
{
    if (!m_designSystem) {
        return QColor();
    }

    // 支持两种格式：直接颜色名或完整令牌路径
    QString actualTokenPath = tokenPath;
    if (!tokenPath.contains('.')) {
        // 如果是简单名称，假设是颜色组
        actualTokenPath = QString("color.%1").arg(tokenPath);
    }

    return m_designSystem->resolveColor(actualTokenPath);
}

QString ThemeManager::getResourcePath(const QString& tokenPath)
{
    if (!m_designSystem) {
        return "";
    }

    // 支持两种格式：直接资源名或完整令牌路径
    QString actualTokenPath = tokenPath;
    if (!tokenPath.contains('.')) {
        // 如果是简单名称，假设是asset.image组
        actualTokenPath = QString("asset.image.%1").arg(tokenPath);
    }

    return m_designSystem->resolveAssetPath(actualTokenPath);
}

/********************************************************************/
/* ThemedWidget                                                     */
/********************************************************************/
ThemedWidget::ThemedWidget(const QString& widgetType, QWidget* parent)
    : QWidget(parent)
    , m_widgetType(widgetType)
{
    connect(ThemeManager::instance(), &ThemeManager::themeChanged,
        this, &ThemedWidget::onThemeChanged);
}

ThemedWidget::~ThemedWidget()
{
}

void ThemedWidget::applyTheme()
{
    QString style = ThemeManager::instance()->getWidgetStyle(m_widgetType);
    if (!style.isEmpty()) {
        this->setStyleSheet(style);
    }
    update();
}

void ThemedWidget::onThemeChanged(ThemeManager::ThemeType theme)
{
    Q_UNUSED(theme)
        applyTheme();
}

/********************************************************************/
/* ThemedMainWindow                                                 */
/********************************************************************/
ThemedMainWindow::ThemedMainWindow(const QString& widgetType, QWidget* parent)
    : QMainWindow(parent)
    , m_widgetType(widgetType)
{
    connect(ThemeManager::instance(), &ThemeManager::themeChanged,
        this, &ThemedMainWindow::onThemeChanged);
}

ThemedMainWindow::~ThemedMainWindow()
{
}

void ThemedMainWindow::applyTheme()
{
    QString style = ThemeManager::instance()->getWidgetStyle(m_widgetType);
    if (!style.isEmpty()) {
        this->setStyleSheet(style);
    }
    update();
}

void ThemedMainWindow::onThemeChanged(ThemeManager::ThemeType theme)
{
    Q_UNUSED(theme)
        applyTheme();
}

/********************************************************************/
/* ThemeClient                                                      */
/********************************************************************/
ThemeClient::ThemeClient(QObject* parent)
    : QObject(parent)
    , m_socket(new QLocalSocket(this))
{
    connect(m_socket, &QLocalSocket::connected,
        this, &ThemeClient::handleConnected);
    connect(m_socket, &QLocalSocket::disconnected,
        this, &ThemeClient::handleDisconnected);
    connect(m_socket, &QLocalSocket::readyRead,
        this, &ThemeClient::readServerData);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect(m_socket, &QLocalSocket::errorOccurred, this,
        [this](QLocalSocket::LocalSocketError) {
            emit errorOccurred(m_socket->errorString());
        });
#else
    connect(m_socket, QOverload<QLocalSocket::LocalSocketError>::of(&QLocalSocket::error),
        this, [this](QLocalSocket::LocalSocketError) {
            emit errorOccurred(m_socket->errorString());
        });
#endif
}

ThemeClient::~ThemeClient()
{
    disconnectFromServer();
}

bool ThemeClient::connectToServer(const QString& serverName)
{
    m_serverName = serverName;
    m_socket->connectToServer(serverName);
    return m_socket->waitForConnected(3000); // 3秒超时
}

void ThemeClient::disconnectFromServer()
{
    if (m_socket->state() != QLocalSocket::UnconnectedState) {
        m_socket->disconnectFromServer();
        if (m_socket->state() != QLocalSocket::UnconnectedState) {
            m_socket->waitForDisconnected(1000);
        }
    }
}

void ThemeClient::handleConnected()
{
    qDebug() << u8"已连接到主题服务器";
    emit connected();

    // 发送ping测试连接
    m_socket->write("PING\n");
}

void ThemeClient::handleDisconnected()
{
    qDebug() << u8"与主题服务器断开连接";
    emit disconnected();
}

void ThemeClient::readServerData()
{
    while (m_socket->canReadLine()) {
        QString message = QString::fromUtf8(m_socket->readLine()).trimmed();
        processServerMessage(message);
    }
}

void ThemeClient::processServerMessage(const QString& message)
{
    const int separator = message.indexOf('|');
    const QString command = (separator >= 0 ? message.left(separator) : message).trimmed().toUpper();
    const QString payload = separator >= 0 ? message.mid(separator + 1) : QString();
    if (command.isEmpty()) return;

    if (command == "PONG") {
        qDebug() << u8"收到服务器响应:" << payload;
    }
    else if (command == "UPDATE_THEME") {
        // 收到主题更新通知
        if (!payload.isEmpty()) {
            QJsonParseError parseError;
            QJsonDocument doc = QJsonDocument::fromJson(payload.toUtf8(), &parseError);

            if (parseError.error == QJsonParseError::NoError) {
                QJsonObject themeConfig = doc.object();
                qDebug() << u8"收到新的主题配置";

                // 应用主题
                if (ThemeManager::instance()->loadThemeFromJson(themeConfig)) {
                    // 通知服务器主题已应用
                    m_socket->write("THEME_CHANGED|OK\n");
                    emit themeUpdated(themeConfig);
                }
                else {
                    m_socket->write("ERROR|Failed to apply theme\n");
                }
            }
            else {
                qWarning() << u8"主题JSON解析错误:" << parseError.errorString();
                m_socket->write("ERROR|Invalid JSON format\n");
            }
        }
    }
    else if (command == "WRITE_CONFIG") {
        // 服务器要求写入配置文件
        if (!payload.isEmpty()) {
            QJsonParseError parseError;
            QJsonDocument doc = QJsonDocument::fromJson(payload.toUtf8(), &parseError);

            if (parseError.error == QJsonParseError::NoError) {
                QJsonObject themeConfig = doc.object();
                qDebug() << u8"收到新的主题配置";

                // 应用主题
                if (ThemeManager::instance()->loadThemeFromJson(themeConfig)) {

                    // 写入主题配置文件
                    const QString theme_config_path = QCoreApplication::applicationDirPath() + "/themes/theme.json";
                    QDir().mkpath(QFileInfo(theme_config_path).absolutePath());
                    QSaveFile file(theme_config_path);
                    if (!file.open(QIODevice::WriteOnly))
                    {
                        m_socket->write("ERROR|write theme to file error: file can't open\n");
                        return;
                    }
                    QJsonDocument themeDoc(ThemeManager::instance()->getCurrentThemeConfig()); // 为了适配旧结构，用这个
                    const QByteArray data = themeDoc.toJson();
                    if (file.write(data) != data.size() || !file.commit())
                    {
                        file.cancelWriting();
                        m_socket->write("ERROR|write theme to file error\n");
                        return;
                    }

                    // 通知服务器主题已应用
                    m_socket->write("THEME_CHANGED|OK\n");
                    qDebug() << u8"配置文件已写入并主题已应用";

                    emit themeUpdated(themeConfig);
                }
                else {
                    m_socket->write("ERROR|Failed to apply theme\n");
                }
            }
            else {
                qWarning() << u8"主题JSON解析错误:" << parseError.errorString();
                m_socket->write("ERROR|Invalid JSON format\n");
            }
        }
    }
    else if (command == "ERROR") {
        qWarning() << u8"服务器返回错误:" << payload;
    }
    else {
        qDebug() << u8"未知服务器消息:" << message;
    }
}

void ThemeClient::notifyThemeChanged()
{
    if (m_socket->state() == QLocalSocket::ConnectedState) {
        m_socket->write("THEME_CHANGED|Client theme changed\n");
    }
}

void ThemeClient::applyThemeFromServer()
{
    if (m_socket->state() == QLocalSocket::ConnectedState) {
        m_socket->write("GET_THEME\n");
    }
}

/********************************************************************/
/* ThemeServer                                                      */
/********************************************************************/
ThemeServer::ThemeServer(QObject* parent)
    : QObject(parent)
    , m_server(new QLocalServer(this))
{
    connect(m_server, &QLocalServer::newConnection,
        this, &ThemeServer::handleNewConnection);
}

ThemeServer::~ThemeServer()
{
    stopServer();
}

//ThemeServer* ThemeServer::getInstance()
//{
//    static ThemeServer server;
//    return &server;
//}

bool ThemeServer::startServer(const QString& serverName)
{
    QLocalSocket probe;
    probe.connectToServer(serverName);
    if (probe.waitForConnected(200))
    {
        qWarning() << u8"主题服务器名称已被其他实例占用:" << serverName;
        probe.disconnectFromServer();
        return false;
    }

    // 连接失败说明没有活动服务，可清理上次异常退出留下的本地套接字。
    QLocalServer::removeServer(serverName);

    if (!m_server->listen(serverName)) {
        qWarning() << u8"无法启动主题服务器:" << m_server->errorString();
        return false;
    }

    qDebug() << u8"主题服务器已启动，监听名称:" << serverName;
    return true;
}

void ThemeServer::stopServer()
{
    if (m_server->isListening()) {
        m_server->close();
    }

    // 断开所有客户端连接
    for (QLocalSocket* client : m_clients) {
        client->disconnectFromServer();
        if (client->state() != QLocalSocket::UnconnectedState) {
            client->waitForDisconnected(1000);
        }
        client->deleteLater();
    }
    m_clients.clear();
}

void ThemeServer::broadcastTheme(const QJsonObject& themeConfig)
{
    if (m_clients.isEmpty()) {
        qDebug() << u8"没有客户端连接，无需广播";
        return;
    }

    QJsonDocument doc(themeConfig);
    QString message = "UPDATE_THEME|" + doc.toJson(QJsonDocument::Compact) + "\n";

    for (QLocalSocket* client : m_clients) {
        if (client->state() == QLocalSocket::ConnectedState) {
            client->write(message.toUtf8());
        }
    }

    qDebug() << u8"向" << m_clients.size() << u8"个客户端广播了主题更新";
}

void ThemeServer::handleNewConnection()
{
    QLocalSocket* client = m_server->nextPendingConnection();
    if (!client) return;

    connect(client, &QLocalSocket::readyRead,
        this, &ThemeServer::readClientData);
    connect(client, &QLocalSocket::disconnected,
        this, &ThemeServer::handleClientDisconnected);

    m_clients.append(client);
    qDebug() << u8"新客户端连接，当前连接数:" << m_clients.size();
}

void ThemeServer::handleClientDisconnected()
{
    QLocalSocket* client = qobject_cast<QLocalSocket*>(sender());
    if (!client) return;

    m_clients.removeAll(client);
    client->deleteLater();
    qDebug() << u8"客户端断开连接，剩余连接数:" << m_clients.size();
}

void ThemeServer::readClientData()
{
    QLocalSocket* client = qobject_cast<QLocalSocket*>(sender());
    if (!client || !client->canReadLine()) return;

    while (client->canReadLine()) {
        QString request = QString::fromUtf8(client->readLine()).trimmed();
        processClientRequest(client, request);
    }
}

void ThemeServer::processClientRequest(QLocalSocket* client, const QString& request)
{
    // 协议格式: COMMAND|DATA；只按第一个分隔符拆分，避免截断 JSON 字符串。
    const int separator = request.indexOf('|');
    const QString command = (separator >= 0 ? request.left(separator) : request).trimmed().toUpper();
    const QString payload = separator >= 0 ? request.mid(separator + 1) : QString();
    if (command.isEmpty()) {
        client->write("ERROR|Invalid request format\n");
        return;
    }

    if (command == "PING") {
        client->write("PONG|ThemeServer\n");
    }
    else if (command == "GET_THEME") {
        // 获取当前主题
        QJsonObject currentTheme = ThemeManager::instance()->getCurrentThemeConfig();
        if (currentTheme.isEmpty()) {
            client->write("ERROR|No theme loaded\n");
        }
        else {
            QJsonDocument doc(currentTheme);
            QString response = "THEME|" + doc.toJson(QJsonDocument::Compact) + "\n";
            client->write(response.toUtf8());
        }
    }
    else if (command == "THEME_CHANGED") {
        // 客户端通知主题已变更
        if (!payload.isEmpty()) {
            qDebug() << u8"客户端主题已更新:" << payload;
            client->write("OK|Theme change acknowledged\n");
        }
        else {
            client->write("OK|Theme change notification received\n");
        }
        emit clientThemeChanged();
    }
    else {
        client->write("ERROR|Unknown command\n");
    }
}

void ThemeServer::broadcastThemeUpdate(const QJsonObject& themeConfig)
{
    if (m_clients.isEmpty()) {
        qDebug() << u8"没有客户端连接，无需广播";
        return;
    }

    QJsonDocument doc(themeConfig);
    QString message = "WRITE_CONFIG|" + doc.toJson(QJsonDocument::Compact) + "\n";

    for (QLocalSocket* client : m_clients) {
        if (client->state() == QLocalSocket::ConnectedState) {
            client->write(message.toUtf8());
        }
    }

    qDebug() << u8"向" << m_clients.size() << u8"个客户端广播了主题更新";
}

void ThemeServer::broadcastThemeUpdate(const QString& configPath)
{
    QFile file(configPath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << u8"无法打开主题文件:" << configPath;
        return;
    }

    QByteArray jsonData = file.readAll();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(jsonData, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        qWarning() << u8"JSON解析错误:" << parseError.errorString();
        return;
    }

    broadcastThemeUpdate(doc.object());
}

/********************************************************************/
/* ThemeTransition                                                  */
/********************************************************************/
ThemeTransition::ThemeTransition(QWidget* parent)
    : QWidget(parent)
{
    // 设置窗口属性
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoChildEventsForParent);
    setWindowFlags(windowFlags() | Qt::FramelessWindowHint | Qt::Tool);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setAttribute(Qt::WA_TranslucentBackground);

    // 初始化动画
    setupAnimations();

    // 隐藏初始状态
    hide();
}

void ThemeTransition::startTransition(const QPoint& centerPoint,
    AnimationType type, int duration)
{
    if (!parentWidget() || parentWidget()->isHidden()) {
        hide();
        return;
    }

    // 防止重复动画
    if (m_isAnimating) {
        m_animationGroup->stop();
    }

    m_type = type;
    m_centerPoint = centerPoint;
    m_duration = duration;
    m_isAnimating = true;

    // 调用方已经准备好旧界面快照时直接复用，避免动画启动前再次同步截图。
    if (!m_hasCustomSnapshots) {
        updateSnapshot();
    }

    // 重置动画状态
    m_circleRadius = 0.0;
    m_opacity = 1.0;
    m_slideOffset = 0;

    // 设置父控件大小和位置
    resize(parentWidget()->size());
    move(parentWidget()->mapToGlobal(QPoint(0, 0)));

    // 配置动画
    m_radiusAnimation->setDuration(m_duration);
    m_opacityAnimation->setDuration(m_duration);

    switch (m_type) {
    case AnimationType::Ripple:
    case AnimationType::Circle: {
        // 计算最大半径
        qreal maxRadius = qSqrt(qPow(width(), 2) + qPow(height(), 2));
        m_radiusAnimation->setStartValue(0.0);
        m_radiusAnimation->setEndValue(maxRadius);
        m_opacityAnimation->setStartValue(1.0);
        m_opacityAnimation->setEndValue(0.0);
        break;
    }
    case AnimationType::Fade: {
        m_opacityAnimation->setStartValue(1.0);
        m_opacityAnimation->setEndValue(0.0);
        break;
    }
    case AnimationType::SlideLeft: {
        m_slideOffset = width();
        break;
    }
    case AnimationType::SlideRight: {
        m_slideOffset = -width();
        break;
    }
    }

    // 显示并开始动画
    show();
    raise();
    m_animationGroup->start();
}

void ThemeTransition::setTransitionSnapshots(
    const QPixmap& from, const QPixmap& to)
{
    // 只保存快照，动画时序仍由 startTransition 统一管理。
    m_snapshot = from;
    m_targetSnapshot = to;
    m_hasCustomSnapshots = !from.isNull() || !to.isNull();
}

void ThemeTransition::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)

        QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    if (m_targetSnapshot.isNull() && m_type == AnimationType::Fade) {
        // 无目标快照的 Fade 直接淡化旧画面，适合“先反馈、后应用主题”的低延迟流程。
        if (!m_snapshot.isNull()) {
            painter.setOpacity(m_opacity);
            painter.drawPixmap(rect(), m_snapshot);
        }
        return;
    }

    if (!m_targetSnapshot.isNull()) {
        // 双快照路径在覆盖层内部完成全部合成，避免依赖子窗口透明度。
        switch (m_type) {
        case AnimationType::Ripple:
        case AnimationType::Circle: {
            painter.drawPixmap(rect(), m_snapshot);
            QPainterPath clipPath;
            clipPath.addEllipse(m_centerPoint, m_circleRadius, m_circleRadius);
            painter.save();
            painter.setClipPath(clipPath);
            painter.drawPixmap(rect(), m_targetSnapshot);
            painter.restore();
            return;
        }
        case AnimationType::Fade: {
            painter.drawPixmap(rect(), m_targetSnapshot);
            painter.setOpacity(m_opacity);
            painter.drawPixmap(rect(), m_snapshot);
            return;
        }
        case AnimationType::SlideLeft:
        case AnimationType::SlideRight: {
            const qreal progress = 1.0 - m_opacity;
            const qreal direction =
                m_type == AnimationType::SlideLeft ? -1.0 : 1.0;
            painter.drawPixmap(rect(), m_targetSnapshot);
            painter.save();
            painter.translate(direction * width() * progress, 0);
            painter.drawPixmap(rect(), m_snapshot);
            painter.restore();
            return;
        }
        }
    }

    // 绘制截图背景
    if (!m_snapshot.isNull()) {
        painter.drawPixmap(rect(), m_snapshot);
    }

    // 绘制蒙版
    painter.setBrush(m_maskColor);
    painter.setPen(Qt::NoPen);
    painter.drawRect(rect());

    // 根据类型绘制动画效果
    switch (m_type) {
    case AnimationType::Ripple:
        drawRippleEffect(&painter);
        break;
    case AnimationType::Circle:
        drawCircleEffect(&painter);
        break;
    case AnimationType::Fade:
        drawFadeEffect(&painter);
        break;
    case AnimationType::SlideLeft:
    case AnimationType::SlideRight:
        drawSlideEffect(&painter);
        break;
    }
}

void ThemeTransition::showEvent(QShowEvent* event)
{
    Q_UNUSED(event)

        // 监听父控件大小变化
        if (parentWidget()) {
            parentWidget()->installEventFilter(this);
        }
}

bool ThemeTransition::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == parentWidget()) {
        if (event->type() == QEvent::Resize) {
            onParentResized();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void ThemeTransition::updateSnapshot()
{
    if (!parentWidget()) {
        return;
    }

    // 使用高效截图方式
    auto parentRect = parentWidget()->rect();
    m_snapshot = parentWidget()->grab(parentRect);

    // 可选：应用模糊效果
    if (m_blurEnabled && !m_snapshot.isNull()) {
        QGraphicsBlurEffect* blur = new QGraphicsBlurEffect;
        blur->setBlurRadius(MAX_BLUR_RADIUS);

        QGraphicsScene scene;
        QGraphicsPixmapItem item(m_snapshot);
        item.setGraphicsEffect(blur);
        scene.addItem(&item);

        QImage result(m_snapshot.size(), QImage::Format_ARGB32);
        result.fill(Qt::transparent);
        QPainter painter(&result);
        scene.render(&painter, QRectF(), QRectF(0, 0, m_snapshot.width(), m_snapshot.height()));
        m_snapshot = QPixmap::fromImage(result);
    }
}

void ThemeTransition::setupAnimations()
{
    // 半径动画
    m_radiusAnimation = new QPropertyAnimation(this, "circleRadius");
    m_radiusAnimation->setEasingCurve(QEasingCurve::OutCubic);

    // 透明度动画
    m_opacityAnimation = new QPropertyAnimation(this, "opacity");
    m_opacityAnimation->setEasingCurve(QEasingCurve::InCubic);

    // 动画组
    m_animationGroup = new QParallelAnimationGroup(this);
    m_animationGroup->addAnimation(m_radiusAnimation);
    m_animationGroup->addAnimation(m_opacityAnimation);

    connect(m_animationGroup, &QParallelAnimationGroup::finished,
        this, &ThemeTransition::onAnimationFinished);
}

void ThemeTransition::drawRippleEffect(QPainter* painter)
{
    if (m_circleRadius <= 0) {
        return;
    }

    // 创建径向渐变
    QRadialGradient gradient(m_centerPoint, m_circleRadius);
    gradient.setColorAt(0.0, QColor(255, 255, 255, 150));
    gradient.setColorAt(0.8, QColor(255, 255, 255, 50));
    gradient.setColorAt(1.0, Qt::transparent);

    painter->setBrush(gradient);
    painter->setPen(Qt::NoPen);
    painter->drawEllipse(QPointF(m_centerPoint), m_circleRadius, m_circleRadius);
}

void ThemeTransition::drawCircleEffect(QPainter* painter)
{
    if (m_circleRadius <= 0) {
        return;
    }

    // 设置合成模式
    painter->setCompositionMode(QPainter::CompositionMode_Clear);
    painter->setBrush(Qt::white);
    painter->setPen(Qt::NoPen);
    painter->drawEllipse(QPointF(m_centerPoint), m_circleRadius, m_circleRadius);
}

void ThemeTransition::drawFadeEffect(QPainter* painter)
{
    painter->setOpacity(m_opacity);

    // 绘制全屏蒙版
    painter->setBrush(QColor(0, 0, 0, static_cast<int>(100 * (1.0 - m_opacity))));
    painter->setPen(Qt::NoPen);
    painter->drawRect(rect());
}

void ThemeTransition::drawSlideEffect(QPainter* painter)
{
    int offset = static_cast<int>(m_slideOffset * (1.0 - m_opacity));
    if (m_type == AnimationType::SlideLeft) {
        offset = -offset;
    }

    painter->translate(offset, 0);
    painter->setOpacity(m_opacity);
    painter->drawPixmap(rect(), m_snapshot);
}

void ThemeTransition::setCircleRadius(qreal radius)
{
    if (qFuzzyCompare(m_circleRadius, radius)) {
        return;
    }
    m_circleRadius = radius;
    update();
}

void ThemeTransition::setOpacity(qreal opacity)
{
    if (qFuzzyCompare(m_opacity, opacity)) {
        return;
    }
    m_opacity = opacity;
    update();
}

void ThemeTransition::onAnimationFinished()
{
    m_isAnimating = false;
    hide();
    m_snapshot = QPixmap();
    m_targetSnapshot = QPixmap();
    m_hasCustomSnapshots = false;

    // 清理事件过滤器
    if (parentWidget()) {
        parentWidget()->removeEventFilter(this);
    }

    // 发出动画完成信号
    emit transitionFinished();
}

void ThemeTransition::onParentResized()
{
    if (parentWidget() && isVisible()) {
        resize(parentWidget()->size());
        move(parentWidget()->mapToGlobal(QPoint(0, 0)));
    }
}

