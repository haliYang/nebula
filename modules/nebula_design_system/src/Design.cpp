#include "nebula/design/Design.h"
#include <QRegularExpression>
#include <QJsonDocument>
#include <QTextStream>
#include <QJsonArray>
#include <QFileInfo>
#include <QDebug>
#include <QFile>
#include <QSaveFile>
#include <cmath>
#include <QDir>
#include <QSet>

/********************************************************************/
/* DesignTokenValue                                                 */
/********************************************************************/
DesignTokenValue::DesignTokenValue()
    : m_type(String), m_value(QString()) {
}

DesignTokenValue::DesignTokenValue(Type type, const QVariant& value)
    : m_type(type), m_value(value) {
    m_rawValue = value.toString();
}

DesignTokenValue::DesignTokenValue(const DesignTokenValue& other)
    : m_type(other.m_type), m_value(other.m_value), m_rawValue(other.m_rawValue) {
}

DesignTokenValue DesignTokenValue::fromColor(const QColor& color) {
    QString colorStr;
    if (color.alpha() == 255) {
        colorStr = color.name(QColor::HexArgb);
    }
    else {
        colorStr = color.name(QColor::HexArgb);
    }
    return DesignTokenValue(Color, colorStr);
}

DesignTokenValue DesignTokenValue::fromDimension(const QString& dimension) {
    return DesignTokenValue(Dimension, dimension);
}

DesignTokenValue DesignTokenValue::fromNumber(qreal number) {
    return DesignTokenValue(Number, number);
}

DesignTokenValue DesignTokenValue::fromString(const QString& str) {
    return DesignTokenValue(String, str);
}

DesignTokenValue DesignTokenValue::fromAsset(const QString& path) {
    return DesignTokenValue(Asset, path);
}

QString DesignTokenValue::toString() const {
    switch (m_type) {
    case Color:
    case Dimension:
    case String:
    case Asset:
        return m_value.toString();
    case Number:
        return QString::number(m_value.toDouble());
    case Boolean:
        return m_value.toBool() ? u8"true" : u8"false";
    default:
        return m_value.toString();
    }
}

QColor DesignTokenValue::toColor() const {
    if (m_type == Color) {
        QString colorStr = m_value.toString();
        if (colorStr.startsWith('#')) {
            return QColor(colorStr);
        }
        else if (colorStr.startsWith(u8"rgb(") || colorStr.startsWith(u8"rgba(")) {
            // 简单解析，实际应用需要更完善的解析
            return QColor(colorStr);
        }
        else {
            // 颜色名称
            return QColor(colorStr);
        }
    }
    else if (m_type == String) {
        return QColor(m_value.toString());
    }
    return QColor();
}

qreal DesignTokenValue::toNumber() const {
    if (m_type == Number) {
        return m_value.toDouble();
    }
    else if (m_type == String) {
        bool ok;
        qreal val = m_value.toString().toDouble(&ok);
        if (ok) return val;
    }
    return 0.0;
}

QString DesignTokenValue::toDimension() const {
    if (m_type == Dimension) {
        return m_value.toString();
    }
    else if (m_type == String) {
        return m_value.toString();
    }
    else if (m_type == Number) {
        return QString::number(m_value.toDouble()) + u8"px";
    }
    return QString();
}

QString DesignTokenValue::toStringValue() const {
    return m_value.toString();
}

QJsonObject DesignTokenValue::toJson() const {
    QJsonObject json;

    // 添加类型
    QString typeStr;
    switch (m_type) {
    case Color: typeStr = u8"color"; break;
    case Dimension: typeStr = u8"dimension"; break;
    case FontFamily: typeStr = u8"fontFamily"; break;
    case FontWeight: typeStr = u8"fontWeight"; break;
    case Duration: typeStr = u8"duration"; break;
    case CubicBezier: typeStr = u8"cubicBezier"; break;
    case Number: typeStr = u8"number"; break;
    case String: typeStr = u8"string"; break;
    case Boolean: typeStr = u8"boolean"; break;
    case Asset: typeStr = u8"asset"; break;
    }

    json[u8"$type"] = typeStr;

    // 添加值
    if (m_type == Number) {
        json[u8"$value"] = m_value.toDouble();
    }
    else if (m_type == Boolean) {
        json[u8"$value"] = m_value.toBool();
    }
    else {
        json[u8"$value"] = m_value.toString();
    }

    return json;
}

DesignTokenValue DesignTokenValue::fromJson(const QJsonObject& json) {
    if (!json.contains(u8"$type") || !json.contains(u8"$value")) {
        return DesignTokenValue();
    }

    QString typeStr = json[u8"$type"].toString();
    QJsonValue valueJson = json[u8"$value"];

    Type type = String;
    if (typeStr == u8"color") type = Color;
    else if (typeStr == u8"dimension") type = Dimension;
    else if (typeStr == u8"fontFamily") type = FontFamily;
    else if (typeStr == u8"fontWeight") type = FontWeight;
    else if (typeStr == u8"duration") type = Duration;
    else if (typeStr == u8"cubicBezier") type = CubicBezier;
    else if (typeStr == u8"number") type = Number;
    else if (typeStr == u8"string") type = String;
    else if (typeStr == u8"boolean") type = Boolean;
    else if (typeStr == u8"asset") type = Asset;

    QVariant value;
    if (type == Number) {
        value = valueJson.toDouble();
    }
    else if (type == Boolean) {
        value = valueJson.toBool();
    }
    else {
        value = valueJson.toString();
    }

    return DesignTokenValue(type, value);
}

DesignTokenValue& DesignTokenValue::operator=(const DesignTokenValue& other) {
    if (this != &other) {
        m_type = other.m_type;
        m_value = other.m_value;
        m_rawValue = other.m_rawValue;
    }
    return *this;
}

bool DesignTokenValue::operator==(const DesignTokenValue& other) const {
    return m_type == other.m_type && m_value == other.m_value;
}

bool DesignTokenValue::operator!=(const DesignTokenValue& other) const {
    return !(*this == other);
}

/********************************************************************/
/* DesignToken                                                      */
/********************************************************************/
DesignToken::DesignToken(const QString& name, QObject* parent)
    : QObject(parent), m_name(name) {
}

DesignToken::DesignToken(const QString& name, const QString& type, QObject* parent)
    : QObject(parent), m_name(name), m_type(type) {
}

void DesignToken::clone(DesignToken* other)
{
    other->m_name = m_name;
    other->m_description = m_description;
    other->m_type = m_type;
    other->m_reference = m_reference;
    other->m_values = m_values;
    other->m_extensions = m_extensions;
    other->m_metadata = m_metadata;
}

QString DesignToken::getTokenPathDirect(DesignToken* token)
{
    if (!token) {
        return QString();
    }

    QStringList pathParts;
    pathParts.prepend(token->name());

    // 获取父组
    TokenGroup* parentGroup = qobject_cast<TokenGroup*>(token->parent());

    // 递归向上获取父组名称
    while (parentGroup) {
        pathParts.prepend(parentGroup->name());

        // 检查下一个父对象是否是 TokenGroup
        QObject* nextParent = parentGroup->parent();
        parentGroup = qobject_cast<TokenGroup*>(nextParent);

        // 如果下一个父对象不是 TokenGroup（可能是 DesignSystem），停止遍历
        if (!parentGroup) {
            break;
        }
    }

    return pathParts.join(".");
}

void DesignToken::setName(const QString& name)
{
    if (m_name != name) {
        m_name = name;
        emit nameChanged(name);
    }
}

void DesignToken::setDescription(const QString& desc) {
    if (m_description != desc) {
        m_description = desc;
        emit descriptionChanged(desc);
    }
}

void DesignToken::setType(const QString& type) {
    if (m_type != type) {
        m_type = type;
        emit typeChanged(type);
    }
}

void DesignToken::setValue(const QString& mode, const DesignTokenValue& value) {
    QString actualMode = mode.isEmpty() ? u8"default" : mode;

    if (!m_values.contains(actualMode) || m_values[actualMode] != value) {
        m_values[actualMode] = value;
        emit valueChanged();
    }
}

DesignTokenValue DesignToken::value(const QString& mode) const {
    QString actualMode = mode.isEmpty() ? u8"default" : mode;

    if (m_values.contains(actualMode)) {
        return m_values[actualMode];
    }/*
    else if (actualMode != u8"default" && m_values.contains(u8"default")) {
        return m_values[u8"default"];
    }*/

    return DesignTokenValue();
}

QStringList DesignToken::availableModes() const {
    return m_values.keys();
}

bool DesignToken::hasMode(const QString& mode) const {
    return m_values.contains(mode);
}

void DesignToken::setReference(const QString& reference) {
    m_reference = reference;
}

void DesignToken::setExtension(const QString& key, const QVariant& value) {
    m_extensions[key] = value;
}

QVariant DesignToken::extension(const QString& key) const {
    return m_extensions.value(key);
}

void DesignToken::setMetadata(const QString& key, const QVariant& value) {
    m_metadata[key] = value;
}

QVariant DesignToken::metadata(const QString& key) const {
    return m_metadata.value(key);
}

QJsonObject DesignToken::toJson() const {
    QJsonObject json;

    // 添加类型
    if (!m_type.isEmpty()) {
        json[u8"$type"] = m_type;
    }

    // 添加描述
    if (!m_description.isEmpty()) {
        json[u8"$description"] = m_description;
    }

    // 添加值（多模式）
    for (auto it = m_values.constBegin(); it != m_values.constEnd(); ++it) {
        QString key = it.key() == u8"default" ? u8"$value" : QString(u8"$value-") + it.key();
        json[key] = it.value().toJson()[u8"$value"];
    }

    // 添加引用
    if (!m_reference.isEmpty()) {
        json[u8"$value"] = QString(u8"{") + m_reference + u8"}";
    }

    // 添加扩展属性
    if (!m_extensions.isEmpty()) {
        QJsonObject extensionsObj;
        for (auto it = m_extensions.constBegin(); it != m_extensions.constEnd(); ++it) {
            if (it.value().type() == QVariant::String) {
                extensionsObj[it.key()] = it.value().toString();
            }
            else if (it.value().type() == QVariant::Int) {
                extensionsObj[it.key()] = it.value().toInt();
            }
            else if (it.value().type() == QVariant::Double) {
                extensionsObj[it.key()] = it.value().toDouble();
            }
            else if (it.value().type() == QVariant::Bool) {
                extensionsObj[it.key()] = it.value().toBool();
            }
        }
        json[u8"$extensions"] = extensionsObj;
    }

    return json;
}

DesignToken* DesignToken::fromJson(const QString& name, const QJsonObject& json, QObject* parent) {
    DesignToken* token = new DesignToken(name, parent);

    // 解析类型
    if (json.contains(u8"$type")) {
        token->setType(json[u8"$type"].toString());
    }

    // 解析描述
    if (json.contains(u8"$description")) {
        token->setDescription(json[u8"$description"].toString());
    }

    // 解析值（支持多模式）
    for (auto it = json.begin(); it != json.end(); ++it) {
        QString key = it.key();
        if (key.startsWith(u8"$value")) {
            QString mode = u8"default";
            if (key != u8"$value") {
                mode = key.mid(7); // 移除 "$value-"
            }

            QJsonObject valueJson;
            valueJson[u8"$type"] = json[u8"$type"].toString();
            valueJson[u8"$value"] = it.value();

            DesignTokenValue value = DesignTokenValue::fromJson(valueJson);
            token->setValue(mode, value);
        }
    }

    // 解析引用
    if (json.contains(u8"$value") && json[u8"$value"].isString()) {
        QString valueStr = json[u8"$value"].toString();
        if (valueStr.startsWith(u8"{") && valueStr.endsWith(u8"}")) {
            token->setReference(valueStr.mid(1, valueStr.length() - 2));
        }
    }

    // 解析扩展属性
    if (json.contains(u8"$extensions") && json[u8"$extensions"].isObject()) {
        QJsonObject extensions = json[u8"$extensions"].toObject();
        for (auto it = extensions.begin(); it != extensions.end(); ++it) {
            token->setExtension(it.key(), it.value().toVariant());
        }
    }

    return token;
}

/********************************************************************/
/* TokenGroup                                                       */
/********************************************************************/
TokenGroup::TokenGroup(const QString& name, QObject* parent)
    : QObject(parent), m_name(name) {
}

void TokenGroup::clone(TokenGroup* other)
{
    if (!other || other == this) {
        return;
    }

    other->m_name = m_name;
    other->m_description = m_description;
    qDeleteAll(other->m_tokens);
    other->m_tokens.clear();
    for (const auto t : m_tokens)
    {
        DesignToken* token = new DesignToken(t->name(), t->type(), other);
        t->clone(token);
        other->m_tokens.append(token);
    }
    qDeleteAll(other->m_subgroups);
    other->m_subgroups.clear();
    for (const auto sg : m_subgroups)
    {
        TokenGroup* subgroup = new TokenGroup(sg->name(), other);
        sg->clone(subgroup);
        other->m_subgroups.append(subgroup);
    }
}

QString TokenGroup::getGroupPathInSystem(TokenGroup* group) {
    if (!group) {
        return QString();
    }

    QStringList pathParts;
    pathParts.prepend(group->name());

    // 递归向上查找父组
    QObject* parent = group->parent();
    while (parent) {
        if (TokenGroup* parentGroup = qobject_cast<TokenGroup*>(parent)) {
            // 如果是 TokenGroup，添加到路径
            pathParts.prepend(parentGroup->name());
            parent = parentGroup->parent();
        }
        else if (DesignSystem* system = qobject_cast<DesignSystem*>(parent)) {
            // 如果是 DesignSystem，停止遍历
            // 可以选择是否包含 DesignSystem 名称
            // 通常不包含，所以这里直接 break
            break;
        }
        else {
            // 其他类型，停止遍历
            break;
        }
    }

    return pathParts.join(".");
}

bool TokenGroup::isContainsToken(const QString& name)
{
    return containsToken(name);
}

void TokenGroup::setName(const QString& name)
{
    if (m_name != name) {
        m_name = name;
        emit nameChanged(name);
    }
}

void TokenGroup::setDescription(const QString& desc) {
    if (m_description != desc) {
        m_description = desc;
        emit descriptionChanged(desc);
    }
}

void TokenGroup::addToken(DesignToken* token) {
    if (!token || containsToken(token->name())) {
        return;
    }

    m_tokens.append(token);
    token->setParent(this);
    emit tokenAdded(token);
}

DesignToken* TokenGroup::token(const QString& name) const {
    DesignToken* t = nullptr;
    for (auto t_ : m_tokens)
    {
        if (t_->name() == name)
        {
            t = t_;
            break;
        }
    }
    return t;
}

QList<DesignToken*> TokenGroup::tokens() const {
    return m_tokens;
}

QStringList TokenGroup::tokenNames() const {
    QStringList names{};
    for (auto t_ : m_tokens)
    {
        names.append(t_->name());
    }
    return names;
}

bool TokenGroup::containsToken(const QString& name) const {
    bool contains = false;
    for (auto t : m_tokens)
    {
        if (t->name() == name)
        {
            contains = true;
        }
    }
    return contains;
}

void TokenGroup::removeToken(const QString& name, bool isDelete) {
    DesignToken* token = this->token(name);
    if (token) {
        m_tokens.removeOne(token);
        if (isDelete)
        {
            delete token;
            token = nullptr;
        }
        emit tokenRemoved(name);
    }
}

void TokenGroup::addSubgroup(TokenGroup* subgroup) {
    if (!subgroup || containsSubgroup(subgroup->name())) {
        return;
    }

    m_subgroups.append(subgroup);
    subgroup->setParent(this);
    emit subgroupAdded(subgroup);
}

TokenGroup* TokenGroup::subgroup(const QString& name) const {
    TokenGroup* sg = nullptr;
    for (auto sg_ : m_subgroups)
    {
        if (sg_->name() == name)
        {
            sg = sg_;
            break;
        }
    }
    return sg;
}

QList<TokenGroup*> TokenGroup::subgroups() const {
    return m_subgroups;
}

QStringList TokenGroup::subgroupNames() const {
    QStringList names{};
    for (auto sg_ : m_subgroups)
    {
        names.append(sg_->name());
    }
    return names;
}

bool TokenGroup::containsSubgroup(const QString& name) const {
    bool contains = false;
    for (auto sg : m_subgroups)
    {
        if (sg->name() == name)
        {
            contains = true;
        }
    }
    return contains;
}

void TokenGroup::removeSubgroup(const QString& name, bool isDelete) {
    TokenGroup* subgroup = this->subgroup(name);
    if (subgroup) {
        m_subgroups.removeOne(subgroup);
        if (isDelete)
        {
            delete subgroup;
            subgroup = nullptr;
        }
        emit subgroupRemoved(name);
    }
}

DesignToken* TokenGroup::findToken(const QString& path) const {
    QStringList parts = path.split('.');
    if (parts.isEmpty()) {
        return nullptr;
    }

    // 检查当前组
    if (parts.size() == 1) {
        return token(parts[0]);
    }

    // 检查子组
    QString subgroupName = parts[0];
    TokenGroup* subgroup = this->subgroup(subgroupName);
    if (subgroup) {
        return subgroup->findToken(parts.mid(1).join('.'));
    }

    return nullptr;
}

DesignToken* TokenGroup::findOrCreateToken(const QString& name, const QString& type) {
    DesignToken* token = this->token(name);
    if (!token) {
        token = new DesignToken(name, this);
        if (!type.isEmpty()) {
            token->setType(type);
        }
        m_tokens.append(token);
        emit tokenAdded(token);
    }
    return token;
}

void TokenGroup::clearTokens() {
    qDeleteAll(m_tokens);
    m_tokens.clear();
}

void TokenGroup::clearSubgroups() {
    qDeleteAll(m_subgroups);
    m_subgroups.clear();
}

QJsonObject TokenGroup::toJson() const {
    QJsonObject json;

    // 添加描述
    if (!m_description.isEmpty()) {
        json[u8"$description"] = m_description;
    }

    // 添加 tokens
    for (DesignToken* token : m_tokens) {
        json[token->name()] = token->toJson();
    }

    // 添加子组
    for (TokenGroup* subgroup : m_subgroups) {
        json[subgroup->name()] = subgroup->toJson();
    }

    return json;
}

TokenGroup* TokenGroup::fromJson(const QString& name, const QJsonObject& json, QObject* parent) {
    TokenGroup* group = new TokenGroup(name, parent);

    // 解析描述
    if (json.contains(u8"$description")) {
        group->setDescription(json[u8"$description"].toString());
    }

    // 解析内容
    for (auto it = json.begin(); it != json.end(); ++it) {
        QString key = it.key();
        if (key == u8"$description") {
            continue; // 已经处理过了
        }

        if (it.value().isObject()) {
            QJsonObject obj = it.value().toObject();

            // 组本身也可以声明 $type，因此只有实际值字段才能判定为 token。
            bool isToken = obj.contains(u8"$value");
            if (!isToken) {
                for (auto valueIt = obj.constBegin(); valueIt != obj.constEnd(); ++valueIt) {
                    if (valueIt.key().startsWith(u8"$value-")) {
                        isToken = true;
                        break;
                    }
                }
            }

            if (isToken) {
                // 这是一个 token
                DesignToken* token = DesignToken::fromJson(key, obj, group);
                if (token) {
                    group->addToken(token);
                }
            }
            else {
                // 这是一个子组
                TokenGroup* subgroup = TokenGroup::fromJson(key, obj, group);
                if (subgroup) {
                    group->addSubgroup(subgroup);
                }
            }
        }
    }

    return group;
}

int TokenGroup::tokenCount() const {
    return m_tokens.size();
}

int TokenGroup::totalTokenCount() const {
    int count = m_tokens.size();
    for (TokenGroup* subgroup : m_subgroups) {
        count += subgroup->totalTokenCount();
    }
    return count;
}

/********************************************************************/
/* DesignSystem                                                     */
/********************************************************************/
DesignSystem::DesignSystem(QObject* parent) : QObject(parent) {
    // 注册默认类型解析器
    registerTypeParser(u8"color", [](const QJsonValue& value, const QString&) {
        return DesignTokenValue::fromColor(QColor(value.toString()));
        });

    registerTypeParser(u8"dimension", [](const QJsonValue& value, const QString&) {
        return DesignTokenValue::fromDimension(value.toString());
        });

    registerTypeParser(u8"number", [](const QJsonValue& value, const QString&) {
        return DesignTokenValue::fromNumber(value.toDouble());
        });

    registerTypeParser(u8"string", [](const QJsonValue& value, const QString&) {
        return DesignTokenValue::fromString(value.toString());
        });

    registerTypeParser(u8"asset", [](const QJsonValue& value, const QString&) {
        return DesignTokenValue::fromAsset(value.toString());
        });
}

DesignSystem::~DesignSystem() {
    clearGroups();
}

void DesignSystem::clone(DesignSystem* other)
{
    if (!other || other == this) {
        return;
    }

    other->m_name = m_name;
    other->m_version = m_version;
    other->m_desc = m_desc;
    other->m_currentMode = m_currentMode;
    qDeleteAll(other->m_groups);
    other->m_groups.clear();
    for (const auto g : m_groups)
    {
        TokenGroup* group = new TokenGroup(g->name(), other);
        g->clone(group);
        other->m_groups.append(group);
    }
    other->m_valueTransformers = m_valueTransformers;
    other->m_availableModes = m_availableModes;
    other->m_batchUpdateDepth = m_batchUpdateDepth;
}

void DesignSystem::setName(const QString& name) {
    if (m_name != name) {
        m_name = name;
        emit nameChanged(name);
    }
}

void DesignSystem::setDescription(const QString& desc)
{
    if (m_desc != desc) {
        m_desc = desc;
        emit descriptionChanged(m_desc);
    }
}

void DesignSystem::setVersion(const QString& version) {
    if (m_version != version) {
        m_version = version;
        emit versionChanged(version);
    }
}

bool DesignSystem::isContainsGroup(const QString& name)
{
    bool contains = false;
    for (auto group : m_groups)
    {
        if (group->name() == name)
        {
            contains = true;
            break;
        }
    }
    return contains;
}

void DesignSystem::setCurrentMode(const QString& mode) {
    if (m_currentMode != mode) {
        m_currentMode = mode;
        emit currentModeChanged(mode);
    }
}

QStringList DesignSystem::availableModes() const {
    return m_availableModes;
}

void DesignSystem::addMode(const QString& mode) {
    //if (!m_availableModes.contains(mode)) {
    //    m_availableModes.append(mode);
    //    emit availableModesChanged();
    //}

    if (!m_availableModes.contains(mode)) {
        m_availableModes.append(mode);

        // === 新增逻辑：为新模式初始化所有Token的值 ===
        beginBatchUpdate(); // 开始批量更新，避免频繁触发systemChanged信号
        try {
            for (TokenGroup* group : m_groups) {
                // 遍历组内所有Token
                group->forEachToken([&](DesignToken* token) {
                    // 为新模式设置值
                    copyDefaultValueToNewMode(token, mode);
                    });
            }
        }
        catch (...) {
            // 异常处理
        }
        endBatchUpdate(); // 结束批量更新，会触发一次systemChanged
        // ==========================================

        emit availableModesChanged();
    }
}

void DesignSystem::removeMode(const QString& mode) {
    if (m_availableModes.contains(mode)) {
        m_availableModes.removeAll(mode);
        emit availableModesChanged();
    }
}

bool DesignSystem::loadFromFile(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << u8"无法打开文件:" << filePath;
        return false;
    }

    QByteArray jsonData = file.readAll();
    file.close();

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(jsonData, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        qWarning() << u8"JSON解析失败:" << filePath << parseError.errorString();
        return false;
    }

    return loadFromJson(doc.object());
}

bool DesignSystem::saveToFile(const QString& filePath) const {
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qWarning() << u8"无法写入文件:" << filePath << file.errorString();
        return false;
    }

    QJsonDocument doc(toJson());
    const QByteArray data = doc.toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        qWarning() << u8"写入文件失败:" << filePath << file.errorString();
        file.cancelWriting();
        return false;
    }

    if (!file.commit()) {
        qWarning() << u8"提交文件失败:" << filePath << file.errorString();
        return false;
    }
    return true;
}

bool DesignSystem::loadFromJson(const QJsonObject& json) {
    beginBatchUpdate();

    try {
        // 清空现有数据
        clearGroups();

        // 解析基本信息
        if (json.contains(u8"name")) {
            setName(json[u8"name"].toString());
        }

        if (json.contains(u8"description")) {
            setDescription(json[u8"description"].toString());
        }

        if (json.contains(u8"version")) {
            setVersion(json[u8"version"].toString());
        }

        if (json.contains(u8"$schema")) {
            // 忽略 schema
        }

        // 解析组
        for (auto it = json.begin(); it != json.end(); ++it) {
            QString key = it.key();
            if (key == u8"name" || key == u8"description" || key == u8"version" || key == u8"$schema") {
                continue;
            }

            if (it.value().isObject()) {
                TokenGroup* group = TokenGroup::fromJson(key, it.value().toObject(), this);
                if (group) {
                    addGroup(group);
                }
            }
        }

        // 更新可用模式
        updateAvailableModes();

        endBatchUpdate();
        return true;
    }
    catch (const std::exception& e) {
        qWarning() << u8"加载JSON时发生错误:" << e.what();
        endBatchUpdate();
        return false;
    }
}

QJsonObject DesignSystem::toJson() const {
    QJsonObject json;

    // 基本信息
    if (!m_name.isEmpty()) {
        json[u8"name"] = m_name;
    }

    if (!m_desc.isEmpty()) {
        json[u8"description"] = m_desc;
    }

    if (!m_version.isEmpty()) {
        json[u8"version"] = m_version;
    }

    // 添加 schema
    json[u8"$schema"] = u8"https://tokens-studio.github.io/sd-transforms";

    // 添加组
    for (TokenGroup* group : m_groups) {
        json[group->name()] = group->toJson();
    }

    return json;
}

bool DesignSystem::importFromOldFormat(const QJsonObject& oldJson) {
    beginBatchUpdate();

    try {
        // 创建颜色组
        TokenGroup* colorGroup = new TokenGroup(u8"color", this);

        if (oldJson.contains(u8"base_colors") && oldJson[u8"base_colors"].isObject()) {
            QJsonObject colors = oldJson[u8"base_colors"].toObject();
            for (auto it = colors.begin(); it != colors.end(); ++it) {
                QString colorName = it.key();
                QString colorValue = it.value().toString();

                DesignToken* token = new DesignToken(colorName, colorGroup);
                token->setType(u8"color");
                token->setValue(u8"default", DesignTokenValue::fromColor(QColor(colorValue)));

                // 尝试智能分类
                if (colorName.contains(u8"background", Qt::CaseInsensitive)) {
                    token->setDescription(u8"背景颜色");
                }
                else if (colorName.contains(u8"text", Qt::CaseInsensitive)) {
                    token->setDescription(u8"文本颜色");
                }
                else if (colorName.contains(u8"border", Qt::CaseInsensitive)) {
                    token->setDescription(u8"边框颜色");
                }
                else if (colorName.contains(u8"primary", Qt::CaseInsensitive)) {
                    token->setDescription(u8"主品牌色");
                }
                else if (colorName.contains(u8"secondary", Qt::CaseInsensitive)) {
                    token->setDescription(u8"次要品牌色");
                }
                else if (colorName.contains(u8"hover", Qt::CaseInsensitive)) {
                    token->setDescription(u8"悬停状态颜色");
                }
                else if (colorName.contains(u8"pressed", Qt::CaseInsensitive)) {
                    token->setDescription(u8"按下状态颜色");
                }
                else if (colorName.contains(u8"checked", Qt::CaseInsensitive)) {
                    token->setDescription(u8"选中状态颜色");
                }
                else if (colorName.contains(u8"disabled", Qt::CaseInsensitive)) {
                    token->setDescription(u8"禁用状态颜色");
                }
                else if (colorName.contains(u8"nav", Qt::CaseInsensitive)) {
                    token->setDescription(u8"导航相关颜色");
                }
                else if (colorName.contains(u8"scroll", Qt::CaseInsensitive)) {
                    token->setDescription(u8"滚动条相关颜色");
                }
                else if (colorName.contains(u8"gradient", Qt::CaseInsensitive)) {
                    token->setDescription(u8"渐变色");
                }
                else if (colorName.contains(u8"info", Qt::CaseInsensitive)) {
                    token->setDescription(u8"信息提示颜色");
                }
                else if (colorName.contains(u8"hint", Qt::CaseInsensitive)) {
                    token->setDescription(u8"提示文本颜色");
                }
                else if (colorName.contains(u8"cancel", Qt::CaseInsensitive)) {
                    token->setDescription(u8"取消按钮颜色");
                }
                else if (colorName.contains(u8"message", Qt::CaseInsensitive)) {
                    token->setDescription(u8"消息框相关颜色");
                }
                else if (colorName.contains(u8"list", Qt::CaseInsensitive)) {
                    token->setDescription(u8"列表相关颜色");
                }
                else if (colorName.contains(u8"button", Qt::CaseInsensitive)) {
                    token->setDescription(u8"按钮相关颜色");
                }
                else if (colorName.contains(u8"label", Qt::CaseInsensitive)) {
                    token->setDescription(u8"标签相关颜色");
                }
                else if (colorName.contains(u8"app", Qt::CaseInsensitive)) {
                    token->setDescription(u8"应用相关颜色");
                }
                else if (colorName.contains(u8"screen", Qt::CaseInsensitive)) {
                    token->setDescription(u8"屏幕相关颜色");
                }
                else if (colorName.contains(u8"style", Qt::CaseInsensitive)) {
                    token->setDescription(u8"样式相关颜色");
                }
                else if (colorName.contains(u8"display", Qt::CaseInsensitive)) {
                    token->setDescription(u8"显示控制相关颜色");
                }
                else if (colorName.contains(u8"navigation", Qt::CaseInsensitive)) {
                    token->setDescription(u8"导航相关颜色");
                }
                else if (colorName.contains(u8"upload", Qt::CaseInsensitive)) {
                    token->setDescription(u8"上传相关颜色");
                }
                else {
                    token->setDescription(u8"颜色变量");
                }

                colorGroup->addToken(token);
            }
        }

        addGroup(colorGroup);

        // 创建资源组
        if (oldJson.contains(u8"resources") && oldJson[u8"resources"].isObject()) {
            TokenGroup* assetGroup = new TokenGroup(u8"asset", this);
            TokenGroup* imageGroup = new TokenGroup(u8"image", assetGroup);

            QJsonObject resources = oldJson[u8"resources"].toObject();
            for (auto it = resources.begin(); it != resources.end(); ++it) {
                QString resourceName = it.key();
                QString resourcePath = it.value().toString();

                DesignToken* token = new DesignToken(resourceName, imageGroup);
                token->setType(u8"asset");
                token->setValue(u8"default", DesignTokenValue::fromAsset(resourcePath));

                if (resourceName.contains(u8"background", Qt::CaseInsensitive)) {
                    token->setDescription(u8"背景图片");
                }
                else if (resourceName.contains(u8"icon", Qt::CaseInsensitive)) {
                    token->setDescription(u8"图标资源");
                }
                else if (resourceName.contains(u8"screen", Qt::CaseInsensitive)) {
                    token->setDescription(u8"屏幕相关资源");
                }
                else if (resourceName.contains(u8"default", Qt::CaseInsensitive)) {
                    token->setDescription(u8"默认资源");
                }
                else {
                    token->setDescription(u8"资源文件");
                }

                imageGroup->addToken(token);
            }

            assetGroup->addSubgroup(imageGroup);
            addGroup(assetGroup);
        }

        // 设置基本信息
        if (oldJson.contains(u8"theme_name")) {
            setName(oldJson[u8"theme_name"].toString());
        }

        if (oldJson.contains(u8"theme_id")) {
            // 可以用于版本或其他标识
        }

        if (oldJson.contains(u8"description")) {
            setDescription(oldJson[u8"description"].toString());
        }

        setVersion(u8"1.0.0");

        // 更新可用模式
        updateAvailableModes();

        endBatchUpdate();
        return true;
    }
    catch (const std::exception& e) {
        qWarning() << u8"导入旧格式时发生错误:" << e.what();
        endBatchUpdate();
        return false;
    }
}

QJsonObject DesignSystem::exportToOldFormat() const {
    QJsonObject oldJson;

    // 主题信息
    oldJson[u8"theme_name"] = m_name;
    oldJson[u8"theme_id"] = m_name.toLower().replace(' ', '_');
    oldJson[u8"description"] = m_desc; /*u8"从Design Tokens转换的主题";*/

    // 颜色
    QJsonObject baseColors;
    TokenGroup* colorGroup = group(u8"color");
    if (colorGroup) {
        colorGroup->forEachToken([&](DesignToken* token) {
            DesignTokenValue value = token->value(u8"default");
            if (value.isColor()) {
                baseColors[token->name()] = value.toString();
            }
            });
    }
    oldJson[u8"base_colors"] = baseColors;

    // 资源
    QJsonObject resources;
    TokenGroup* assetGroup = group(u8"asset");
    if (assetGroup) {
        TokenGroup* imageGroup = assetGroup->subgroup(u8"image");
        if (imageGroup) {
            imageGroup->forEachToken([&](DesignToken* token) {
                if (token->type() == u8"asset") {
                    resources[token->name()] = token->value(u8"default").toString();
                }
                });
        }
    }
    oldJson[u8"resources"] = resources;

    // widget_styles 需要单独处理，因为新格式不包含样式
    // 这里可以留空，或者从模板生成
    QJsonObject widgetStyles;
    oldJson[u8"widget_styles"] = widgetStyles;

    return oldJson;
}

void DesignSystem::addGroup(TokenGroup* group) {
    if (!group || isContainsGroup(group->name())) {
        return;
    }

    m_groups.append(group);
    group->setParent(this);
    emit groupAdded(group);

    if (!isBatchUpdating()) {
        emit systemChanged();
    }
}

TokenGroup* DesignSystem::group(const QString& name) const {
    TokenGroup* g = nullptr;
    for (auto g_ : m_groups)
    {
        if (g_->name() == name)
        {
            g = g_;
            break;
        }
    }
    return g;
}

QList<TokenGroup*> DesignSystem::groups() const {
    return m_groups;
}

QStringList DesignSystem::groupNames() const {
    QStringList names{};
    for (auto g_ : m_groups)
    {
        names.append(g_->name());
    }
    return names;
}

void DesignSystem::removeGroup(const QString& name, bool isDelete) {
    TokenGroup* group = this->group(name);
    if (group) {
        m_groups.removeOne(group);
        if (isDelete)
        {
            delete group;
            group = nullptr;
        }
        emit groupRemoved(name);

        if (!isBatchUpdating()) {
            emit systemChanged();
        }
    }
}

void DesignSystem::clearGroups() {
    qDeleteAll(m_groups);
    m_groups.clear();
}

DesignToken* DesignSystem::findToken(const QString& tokenPath) const {
    QStringList parts = tokenPath.split('.');
    if (parts.isEmpty()) {
        return nullptr;
    }

    // 查找起始组
    QString groupName = parts[0];
    TokenGroup* group = this->group(groupName);
    if (group) {
        TokenGroup* startGroup = group;
        if (parts.size() == 1) {
            return nullptr; // 只指定了组名
        }
        return findTokenInternal(parts.mid(1).join('.'), startGroup);
    }

    return nullptr;
}

DesignToken* DesignSystem::findTokenInternal(const QString& path, TokenGroup* startGroup) const {
    return startGroup->findToken(path);
}

QList<DesignToken*> DesignSystem::findAllTokens() const {
    QList<DesignToken*> tokens;

    for (TokenGroup* group : m_groups) {
        group->forEachToken([&](DesignToken* token) {
            tokens.append(token);
            });
    }

    return tokens;
}

DesignTokenValue DesignSystem::resolveToken(const QString& tokenPath,
    const QString& mode,
    int maxDepth) const {
    if (maxDepth <= 0) {
        qWarning() << u8"递归深度超过限制:" << tokenPath;
        return DesignTokenValue();
    }

    QString actualMode = mode.isEmpty() ? m_currentMode : mode;

    // 查找 token
    DesignToken* token = findToken(tokenPath);
    if (!token) {
        qWarning() << u8"未找到Token:" << tokenPath;
        return DesignTokenValue();
    }

    // 检查是否是引用
    if (token->isReference()) {
        return resolveReference(token->reference(), actualMode, maxDepth - 1);
    }

    // 获取值
    DesignTokenValue value = token->value(actualMode);
    if (value.type() == DesignTokenValue::String) {
        QString strValue = value.toString();
        // 检查是否是内联引用
        if (strValue.startsWith(u8"{") && strValue.endsWith(u8"}")) {
            QString ref = strValue.mid(1, strValue.length() - 2);
            return resolveReference(ref, actualMode, maxDepth - 1);
        }
    }

    return value;
}

DesignTokenValue DesignSystem::resolveReference(const QString& reference,
    const QString& currentMode,
    int depth) const {
    return resolveToken(reference, currentMode, depth);
}

QMap<QString, DesignTokenValue> DesignSystem::resolveTokens(const QStringList& tokenPaths,
    const QString& mode) const {
    QMap<QString, DesignTokenValue> result;

    for (const QString& path : tokenPaths) {
        result[path] = resolveToken(path, mode);
    }

    return result;
}

QString DesignSystem::resolveTemplate(const QString& templateStr, const QString& mode) const
{
    struct Replacement {
        int start;
        int length;
        QString newText;
    };

    QString result = templateStr;
    QString actualMode = mode.isEmpty() ? m_currentMode : mode;

    // 将模板按行分割，逐行处理
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    QStringList lines = result.split('\n', Qt::KeepEmptyParts);
#else
    QStringList lines = result.split('\n', QString::KeepEmptyParts);
#endif

    for (int i = 0; i < lines.size(); i++) {
        QString line = lines[i];

        // 只在当前行内查找{}引用
        // 只匹配最内层的令牌引用，避免把外层 CSS 规则块误当成令牌。
        QRegularExpression refRegex(u8"\\{([^{}\\s:;]+)\\}");
        QRegularExpressionMatchIterator it = refRegex.globalMatch(line);

        // 收集当前行的所有替换项
        QVector<Replacement> replacements;

        while (it.hasNext()) {
            QRegularExpressionMatch match = it.next();
            QString ref = match.captured(1);

            // 确保引用在同一行内（不包含换行符）
            if (!ref.contains('\n')) {
                DesignTokenValue value = resolveToken(ref, actualMode);
                QString newText = value.toString();

                if (!newText.isEmpty()) {
                    replacements.append({
                        match.capturedStart(),
                        match.capturedLength(),
                        newText
                        });
                }
            }
        }

        // 从后向前执行替换，避免位置偏移
        for (int j = replacements.size() - 1; j >= 0; j--) {
            const Replacement& repl = replacements[j];
            line.replace(repl.start, repl.length, repl.newText);
        }

        lines[i] = line;
    }

    return lines.join('\n');
}

QColor DesignSystem::resolveColor(const QString& tokenPath, const QColor& fallback) const {
    DesignTokenValue value = resolveToken(tokenPath);
    if (value.isColor()) {
        return value.toColor();
    }
    return fallback;
}

int DesignSystem::resolvePixelSize(const QString& tokenPath, int fallback) const {
    DesignTokenValue value = resolveToken(tokenPath);
    if (value.isDimension()) {
        QString dim = value.toDimension();
        // 简单解析，移除单位
        if (dim.endsWith(u8"px")) {
            bool ok;
            int val = dim.left(dim.length() - 2).toInt(&ok);
            if (ok) return val;
        }
    }
    else if (value.isNumber()) {
        return static_cast<int>(value.toNumber());
    }
    return fallback;
}

QString DesignSystem::resolveString(const QString& tokenPath, const QString& fallback) const {
    DesignTokenValue value = resolveToken(tokenPath);
    return value.toString().isEmpty() ? fallback : value.toString();
}

QString DesignSystem::resolveAssetPath(const QString& tokenPath, const QString& fallback) const {
    DesignTokenValue value = resolveToken(tokenPath);
    if (value.isAsset()) {
        return value.toString();
    }
    return fallback;
}

void DesignSystem::registerTypeParser(const QString& type, ValueParser parser) {
    m_typeParsers[type] = parser;
}

void DesignSystem::registerValueTransformer(const QString& key, ValueTransformer transformer) {
    m_valueTransformers[key] = transformer;
}

bool DesignSystem::validate() const {
    // 这里可以实现验证逻辑
    // 例如：检查是否有循环引用，检查类型是否匹配等
    return true;
}

QStringList DesignSystem::validationErrors() const {
    QStringList errors;
    // 实现具体的验证逻辑
    return errors;
}

int DesignSystem::totalTokenCount() const {
    int count = 0;
    for (TokenGroup* group : m_groups) {
        count += group->totalTokenCount();
    }
    return count;
}

int DesignSystem::groupCount() const {
    return m_groups.size();
}

void DesignSystem::beginBatchUpdate() {
    m_batchUpdateDepth++;
    if (m_batchUpdateDepth == 1) {
        emit batchUpdateStarted();
    }
}

void DesignSystem::endBatchUpdate() {
    m_batchUpdateDepth--;
    if (m_batchUpdateDepth <= 0) {
        m_batchUpdateDepth = 0;
        emit batchUpdateFinished();
        emit systemChanged();
    }
}

void DesignSystem::updateAvailableModes() {
    m_availableModes.clear();
    m_availableModes << u8"default";

    for (TokenGroup* group : m_groups) {
        group->forEachToken([&](DesignToken* token) {
            QStringList modes = token->availableModes();
            for (const QString& mode : modes) {
                if (mode != u8"default" && !m_availableModes.contains(mode)) {
                    m_availableModes << mode;
                }
            }
            });
    }

    emit availableModesChanged();
}

void DesignSystem::emitTokenChanged(const QString& tokenPath) {
    emit tokenChanged(tokenPath);
    if (!isBatchUpdating()) {
        emit systemChanged();
    }
}

void DesignSystem::copyDefaultValueToNewMode(DesignToken* token, const QString& newMode)
{
    if (!token) {
        return;
    }

    // 1. 检查新模式是否已有值
    if (token->hasMode(newMode)) {
        return; // 已存在，不覆盖
    }

    // 2. 如果是显式引用，保持引用关系
    if (token->isReference()) {
        return; // 不设置具体值，保持引用
    }

    // 3. 获取默认值
    DesignTokenValue defaultValue = token->value(u8"default");

    // 4. 检查默认值是否有效
    bool isValidValue = false;

    switch (defaultValue.type()) {
    case DesignTokenValue::String:
        isValidValue = !defaultValue.toString().isEmpty();
        break;
    case DesignTokenValue::Color:
        isValidValue = defaultValue.toColor().isValid();
        break;
    case DesignTokenValue::Number:
        isValidValue = true; // 数字总是有效的
        break;
    case DesignTokenValue::Dimension:
        isValidValue = !defaultValue.toDimension().isEmpty();
        break;
    case DesignTokenValue::Asset:
        isValidValue = !defaultValue.toString().isEmpty();
        break;
    default:
        isValidValue = false;
    }
    // !!!!!!!!!!!!!! 这里直接是有效的，因为对于switch暂时不想完善所有类型的有效性判断。
    isValidValue = true;

    // 5. 复制值
    if (isValidValue) {
        // 检查是否是内联引用
        if (defaultValue.type() == DesignTokenValue::String) {
            QString strValue = defaultValue.toString();
            if (strValue.startsWith(u8"{") && strValue.endsWith(u8"}")) {
                // 内联引用，保持引用
                token->setValue(newMode, defaultValue);
            }
            else {
                // 普通字符串，复制
                token->setValue(newMode, defaultValue);
            }
        }
        else {
            // 非字符串类型，直接复制
            token->setValue(newMode, defaultValue);
        }
    }
}

/********************************************************************/
/* DesignConfigMgr                                                  */
/********************************************************************/
DesignConfigMgr* DesignConfigMgr::m_instance = nullptr;

DesignConfigMgr::DesignConfigMgr(QObject* parent)
    : QObject(parent)
    , m_connObj(nullptr)
    , m_initialized(false)
{
}

DesignConfigMgr::~DesignConfigMgr()
{
    if (m_connObj) {
        m_connObj->closeConnection();
        delete m_connObj;
    }
}

DesignConfigMgr* DesignConfigMgr::getInstance()
{
    if (!m_instance) {
        m_instance = new DesignConfigMgr();
    }
    return m_instance;
}

bool DesignConfigMgr::initialize(const QString& dbPath)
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
    m_connInfo.connectionName = "DesignConfigDB";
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

bool DesignConfigMgr::createTables()
{
    if (!m_connObj) {
        m_lastError = "Database not initialized";
        return false;
    }

    // 设计配置表
    QString createDesignTable = u8R"(
        CREATE TABLE IF NOT EXISTS design_configs (
            uuid TEXT PRIMARY KEY,
            design_id TEXT NOT NULL,
            design_name TEXT NOT NULL,
            description TEXT,
            created_time TEXT,
            last_modified_time TEXT,
            design_system_json TEXT NOT NULL,  -- 设计系统配置 JSON
            metadata_json TEXT,                 -- 元数据 JSON
            UNIQUE(uuid)
        )
    )";

    if (!m_connObj->exec(createDesignTable)) {
        m_lastError = m_connObj->lastError();
        return false;
    }

    // 创建索引
    QString createIndex1 = "CREATE INDEX IF NOT EXISTS idx_design_name ON design_configs(design_name)";
    QString createIndex2 = "CREATE INDEX IF NOT EXISTS idx_design_modified ON design_configs(last_modified_time)";

    m_connObj->exec(createIndex1);
    m_connObj->exec(createIndex2);

    return true;
}

bool DesignConfigMgr::checkDatabase()
{
    if (!m_initialized || !m_connObj) {
        m_lastError = "Database not initialized";
        return false;
    }
    return true;
}

bool DesignConfigMgr::designExists(const QString& configId)
{
    if (!checkDatabase() || configId.isEmpty()) {
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    query.prepare("SELECT COUNT(*) FROM design_configs WHERE uuid = ?");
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

bool DesignConfigMgr::designExistsByName(const QString& name)
{
    if (!checkDatabase() || name.isEmpty()) {
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    query.prepare("SELECT COUNT(*) FROM design_configs WHERE design_name = ?");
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

bool DesignConfigMgr::saveDesignConfig(std::shared_ptr<DesignConfig> config)
{
    if (!checkDatabase() || !config) {
        m_lastError = "Invalid parameters or database not initialized";
        return false;
    }

    // 检查是否已存在
    if (!config->uuid.isEmpty() && designExists(config->uuid)) {
        m_lastError = QString("Design config with uuid '%1' already exists").arg(config->uuid);
        return false;
    }

    // 确保uuid
    if (config->uuid.isEmpty()) {
        config->uuid = QUuid::createUuid().toString();
    }

    // 确保design_id
    if (config->design_id.isEmpty()) {
        config->design_id = config->design_name.toLower().replace(" ", "_");
    }

    // 时间戳
    if (config->createdTime.isNull()) {
        config->createdTime = QDateTime::currentDateTime();
    }
    config->lastModifiedTime = QDateTime::currentDateTime();

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    QString sql = R"(
        INSERT INTO design_configs 
        (uuid, design_id, design_name, description, created_time, last_modified_time, design_system_json, metadata_json)
        VALUES (?, ?, ?, ?, ?, ?, ?, ?)
    )";

    if (!query.prepare(sql)) {
        m_lastError = QString("Failed to prepare SQL: %1").arg(query.lastError().text());
        return false;
    }

    query.addBindValue(config->uuid);
    query.addBindValue(config->design_id);
    query.addBindValue(config->design_name);
    query.addBindValue(config->description);
    query.addBindValue(config->createdTime.toString(Qt::ISODate));
    query.addBindValue(config->lastModifiedTime.toString(Qt::ISODate));
    query.addBindValue(designConfigToDesignSystem(config));
    query.addBindValue(QJsonDocument(config->metadata).toJson(QJsonDocument::Compact));

    if (!query.exec()) {
        m_lastError = QString("Failed to execute SQL: %1").arg(query.lastError().text());
        return false;
    }

    qDebug() << "Design config saved successfully, uuid:" << config->uuid;
    emit designConfigAdded(config->uuid);
    return true;
}

bool DesignConfigMgr::updateDesignConfig(std::shared_ptr<DesignConfig> config)
{
    if (!checkDatabase() || !config || config->uuid.isEmpty()) {
        m_lastError = "Invalid parameters";
        return false;
    }

    // 检查是否存在
    if (!designExists(config->uuid)) {
        m_lastError = QString("Design config with uuid '%1' does not exist").arg(config->uuid);
        return false;
    }

    // 更新时间
    config->lastModifiedTime = QDateTime::currentDateTime();

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    QString sql = R"(
        UPDATE design_configs 
        SET design_id = ?, design_name = ?, description = ?, last_modified_time = ?, 
            design_system_json = ?, metadata_json = ?
        WHERE uuid = ?
    )";

    if (!query.prepare(sql)) {
        m_lastError = QString("Failed to prepare SQL: %1").arg(query.lastError().text());
        return false;
    }

    query.addBindValue(config->design_id);
    query.addBindValue(config->design_name);
    query.addBindValue(config->description);
    query.addBindValue(config->lastModifiedTime.toString(Qt::ISODate));
    query.addBindValue(designConfigToDesignSystem(config));
    query.addBindValue(QJsonDocument(config->metadata).toJson(QJsonDocument::Compact));
    query.addBindValue(config->uuid);

    if (!query.exec()) {
        m_lastError = QString("Failed to execute SQL: %1").arg(query.lastError().text());
        return false;
    }

    qDebug() << "Design config updated successfully, uuid:" << config->uuid;
    emit designConfigUpdated(config->uuid);
    return query.numRowsAffected() > 0;
}

bool DesignConfigMgr::saveOrUpdateDesignConfig(std::shared_ptr<DesignConfig> config)
{
    if (!checkDatabase() || !config) {
        m_lastError = "Invalid parameters or database not initialized";
        return false;
    }

    bool exists = false;
    if (!config->uuid.isEmpty()) {
        exists = designExists(config->uuid);
    }

    if (exists) {
        return updateDesignConfig(config);
    }
    else {
        return saveDesignConfig(config);
    }
}

bool DesignConfigMgr::deleteDesignConfig(const QString& configId)
{
    if (!checkDatabase() || configId.isEmpty()) {
        m_lastError = "Invalid parameters";
        return false;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    query.prepare("DELETE FROM design_configs WHERE uuid = ?");
    query.addBindValue(configId);

    if (!query.exec()) {
        m_lastError = QString("Failed to delete design config: %1").arg(query.lastError().text());
        return false;
    }

    qDebug() << "Design config deleted successfully, uuid:" << configId;
    emit designConfigDeleted(configId);
    return query.numRowsAffected() > 0;
}

std::shared_ptr<DesignConfig> DesignConfigMgr::getDesignConfig(const QString& configId)
{
    if (!checkDatabase() || configId.isEmpty()) {
        m_lastError = "Invalid parameters";
        return nullptr;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);

    query.prepare("SELECT * FROM design_configs WHERE uuid = ?");
    query.addBindValue(configId);

    if (!query.exec()) {
        m_lastError = QString("Failed to query design config: %1").arg(query.lastError().text());
        return nullptr;
    }

    if (query.next()) {
        return buildDesignConfigFromQuery(query);
    }

    m_lastError = "Design config not found";
    return nullptr;
}

QVector<std::shared_ptr<DesignConfig>> DesignConfigMgr::getAllDesignConfigs()
{
    QVector<std::shared_ptr<DesignConfig>> configs;

    if (!checkDatabase()) {
        return configs;
    }

    QString sql = "SELECT * FROM design_configs ORDER BY last_modified_time DESC";
    QSqlQuery query = m_connObj->execQuery(sql);

    if (!query.isActive() || query.lastError().isValid()) {
        m_lastError = query.lastError().text();
        return configs;
    }

    while (query.next()) {
        auto config = buildDesignConfigFromQuery(query);
        if (config) {
            configs.append(config);
        }
    }

    return configs;
}

QVector<std::shared_ptr<DesignConfig>> DesignConfigMgr::getDesignConfigsByName(const QString& name)
{
    QVector<std::shared_ptr<DesignConfig>> configs;

    if (!checkDatabase()) {
        return configs;
    }

    QSqlDatabase db = QSqlDatabase::database(m_connInfo.connectionName);
    QSqlQuery query(db);
    if (!query.prepare("SELECT * FROM design_configs WHERE design_name LIKE ? ORDER BY last_modified_time DESC")) {
        m_lastError = query.lastError().text();
        return configs;
    }
    query.addBindValue("%" + name + "%");

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return configs;
    }

    while (query.next()) {
        auto config = buildDesignConfigFromQuery(query);
        if (config) {
            configs.append(config);
        }
    }

    return configs;
}

bool DesignConfigMgr::saveDesignConfigs(const QVector<std::shared_ptr<DesignConfig>>& configs)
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
        if (!saveDesignConfig(config)) {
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

bool DesignConfigMgr::deleteDesignConfigs(const QVector<QString>& configIds)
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
        if (!deleteDesignConfig(configId)) {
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

int DesignConfigMgr::getDesignConfigCount()
{
    if (!checkDatabase()) {
        return -1;
    }

    QString sql = "SELECT COUNT(*) FROM design_configs";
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

QString DesignConfigMgr::lastError() const
{
    return m_lastError;
}

QByteArray DesignConfigMgr::designConfigToJson(std::shared_ptr<DesignConfig> config)
{
    if (!config) {
        return QByteArray();
    }

    QJsonDocument doc(config->toJson());
    return doc.toJson(QJsonDocument::Indented);
}

QByteArray DesignConfigMgr::designConfigToDesignSystem(std::shared_ptr<DesignConfig> config)
{
    if (!config) {
        return QByteArray();
    }

    QJsonDocument doc(config->design_system);
    return doc.toJson(QJsonDocument::Indented);
}

std::shared_ptr<DesignConfig> DesignConfigMgr::jsonToDesignConfig(const QByteArray& jsonData)
{
    QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    if (doc.isObject()) {
        auto config = std::make_shared<DesignConfig>();
        *config = DesignConfig::fromJson(doc.object());
        return config;
    }
    return nullptr;
}

std::shared_ptr<DesignConfig> DesignConfigMgr::createFromDesignSystem(DesignSystem* designSystem,
    const QString& name,
    const QString& description)
{
    if (!designSystem) {
        m_lastError = "DesignSystem is null";
        return nullptr;
    }

    if (name.isEmpty()) {
        m_lastError = "Design name cannot be empty";
        return nullptr;
    }

    auto config = std::make_shared<DesignConfig>();
    config->uuid = QUuid::createUuid().toString();
    config->design_id = name.toLower().replace(" ", "_");
    config->design_name = name;
    config->description = description.isEmpty() ? QString("Design system: %1").arg(name) : description;
    config->createdTime = QDateTime::currentDateTime();
    config->lastModifiedTime = config->createdTime;

    // 从DesignSystem获取JSON配置
    config->design_system = designSystem->toJson();

    // 设置元数据
    QJsonObject metadata;
    metadata["author"] = "System";
    metadata["version"] = "1.0.0";
    metadata["created_from"] = "DesignSystem";
    config->metadata = metadata;

    return config;
}

bool DesignConfigMgr::importFromTokensStudioJson(const QString& filePath, const QString& designName)
{
    if (!checkDatabase()) {
        return false;
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_lastError = QString("Failed to open file: %1").arg(filePath);
        return false;
    }

    QByteArray jsonData = file.readAll();
    file.close();

    QJsonDocument doc = QJsonDocument::fromJson(jsonData);
    if (doc.isNull() || !doc.isObject()) {
        m_lastError = "Invalid JSON format";
        return false;
    }

    QJsonObject jsonObj = doc.object();

    // 创建一个DesignSystem实例来验证和转换
    DesignSystem designSystem;
    if (!designSystem.loadFromJson(jsonObj)) {
        m_lastError = "Failed to load design system from JSON";
        return false;
    }

    // 创建配置
    QString name = designName;
    if (name.isEmpty()) {
        if (jsonObj.contains("name")) {
            name = jsonObj["name"].toString();
        }
        else {
            QFileInfo fileInfo(filePath);
            name = fileInfo.completeBaseName();
        }
    }

    QString description = jsonObj.contains("description") ?
        jsonObj["description"].toString() :
        QString("Imported from: %1").arg(QFileInfo(filePath).fileName());

    auto config = createFromDesignSystem(&designSystem, name, description);
    if (!config) {
        return false;
    }

    // 保存到数据库
    return saveDesignConfig(config);
}

bool DesignConfigMgr::exportToTokensStudioJson(const QString& configId, const QString& filePath)
{
    auto config = getDesignConfig(configId);
    if (!config) {
        return false;
    }

    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        m_lastError = QString("Failed to open file for writing: %1 (%2)")
            .arg(filePath, file.errorString());
        return false;
    }

    QByteArray jsonData = QJsonDocument(config->design_system).toJson(QJsonDocument::Indented);
    qint64 bytesWritten = file.write(jsonData);

    if (bytesWritten != jsonData.size()) {
        m_lastError = QString("Failed to write to file: %1 (%2)")
            .arg(filePath, file.errorString());
        file.cancelWriting();
        return false;
    }

    if (!file.commit()) {
        m_lastError = QString("Failed to commit file: %1 (%2)")
            .arg(filePath, file.errorString());
        return false;
    }

    qDebug() << "Design config exported successfully:" << filePath;
    return true;
}

std::shared_ptr<DesignConfig> DesignConfigMgr::buildDesignConfigFromQuery(const QSqlQuery& query)
{
    auto config = std::make_shared<DesignConfig>();
    config->uuid = query.value("uuid").toString();
    config->design_id = query.value("design_id").toString();
    config->design_name = query.value("design_name").toString();
    config->description = query.value("description").toString();
    config->createdTime = QDateTime::fromString(query.value("created_time").toString(), Qt::ISODate);
    config->lastModifiedTime = QDateTime::fromString(query.value("last_modified_time").toString(), Qt::ISODate);

    // 从design_system_json字段读取
    config->design_system = QJsonDocument::fromJson(query.value("design_system_json").toByteArray()).object();

    // 从metadata_json字段读取
    config->metadata = QJsonDocument::fromJson(query.value("metadata_json").toByteArray()).object();

    return config;
}


