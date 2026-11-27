#pragma once
#include <QtSql>
#include <QString>
#include <QVector>
#include <QVariantList>
#include <QJsonObject>
#include <QVariantMap>

#include "DBConnDefine.h"

class ConnObj
{
public:
	ConnObj(const ConnectionInfo& connInfo);
	virtual ~ConnObj();

	const ConnectionInfo& connInfo() const;

	virtual QSqlDatabase connection();
	QSqlDatabase getDB();

	bool testConnection();

	bool exec(const QString& sql);
	QSqlQuery execQuery(const QString& sql);

	bool queryColumn(const QString& sql, QVariantList& columnData);

	QString lastError() const;
	void setLastError(const QString& error);

	void closeConnection();

	bool reConnection();

	bool setConnInfo(const ConnectionInfo& connInfo);
public:
	//1、查询单个数据；
	bool querySingle(const QString& strSql, QVariant& singleData);

	//检查在指定数据库中是否包括数据表
	bool queryContainsInDB(const QString& dbName, const QString& tableName);

	//获取表的全部字段名
	bool queryTableFieldNames(const QString& tableName, QStringList& fieldNames);

	//获取重设了time的类型为CHAR(26)后，再将其他字段名拼接起来的用于查询的字符串
	//形如:“SELECT CAST(`TIME` AS CHAR(26)) AS `time`,`field1`,`field2` FROM `table`”
	bool queryTableFieldNamesToTimeSelectStr(const QString& tableName, QString& fieldNames);

	//获取重设了time的类型为CHAR(26)后，再将其他字段名拼接起来的字符串
	//形如:“CAST(`TIME` AS CHAR(26)) AS `time`,`field1`,`field2`”
	bool getTableFieldNamesToTimeStr(const QString& tableName, QString& fieldNames);

	//获取时间范围查询的查询字符串
	bool getTimeRangeQueryStr(const QString& tableName, const QPair<QString, QString>& timeRange, QString& queryStr);

	//获取单字段查询的查询字符串
	bool getSingleFieldQueryStr(const QString& tableName, const QString& needStr, QString& queryStr);

	//获取标签查询的查询字符串
	bool getTagQueryStr(const QString& tableName, const QString& tagQueryNeedStr, QString& queryStr);

	//获取时间范围+单字段查询的查询字符串
	bool timeRangeAndSingleFieldQueryStr(const QString& tableName, const QPair<QString, QString>& timeRange, const QString& needStr, QString& queryStr);

	//获取时间范围+标签查询的查询字符串
	bool timeRangeAndTagQueryStr(const QString& tableName, const QPair<QString, QString>& timeRange, const QString& tagQueryNeedStr, QString& queryStr);

	//获取标签+单字段查询的查询字符串
	bool tagAndSingleFieldQueryStr(const QString& tableName, const QString& tagQueryNeedStr, const QString& needStr, QString& queryStr);

	//获取时间范围+标签+单字段查询的查询字符串
	bool timeRangeAndTagAndSingleFieldQueryStr(const QString& tableName, const QPair<QString, QString>& timeRange, const QString& tagQueryNeedStr, const QString& needStr, QString& queryStr);

	//获取表中的所有标签名
	bool getTagNames(const QString& tableName, QStringList& tagNames);

	//获取连接下的所有数据库名和其对应的表名
	bool getAllDBNameInConnectName(const QString& connectName, QMultiMap<QString, QString>& dbNames2TableNames);

	//获取数据总量
	bool getTableDataTotalRowCount(const QString& tableName, int& count);

	//获取数据总量-根据条件
	bool getTableDataTotalRowCount(const QString& tableName, int& count, const QString& condition);
protected:
	void generateUuid();
protected:
	ConnectionInfo m_ConnInfo{};
	QString m_lassError{};

	QString m_tmp_firstColName{}; //第一列的名称
};

class ConnMember : public ConnObj
{
public:
	ConnMember(const QString &groupConnName, const ConnectionInfo& connInfo);
	~ConnMember();

	QVariantList allTableNames();
	QString groupConnName() const;
protected:
	bool getAllTableNamesInDb(QVariantList& tableNames);
private:
	QString m_groupConnName;
};

class DBConnects;
class DBConnectGroup
{
public:
	DBConnectGroup(const ConnectionInfo& connInfo);
	~DBConnectGroup();

	ConnectionInfo connGroupInfo() const;
	QString lastError() const;

	QSqlDatabase connection();

	void setConnected(bool connected);
	bool isConnected() const;

	void closeGroupConn();

	QVariantList allDbNames();

	QMap<QString, QVariantList> getDbName2TableNamesMap();

	ConnMember* getConnMember(const QString& dbName, const QString& tableName);
	
	bool generateMembers();

	bool setConnInfo(const ConnectionInfo& connInfo);
protected:
	bool getAllDbNamesInConn(QVariantList &dbNames);
	bool isContains(const QString& groupConnName, const ConnectionInfo& memberConnInfo) const;
private:
	void cleanMember();
	QVector<ConnMember*> m_connMembers;
	const QString g_memberSubName{ "conn_member" };
	ConnObj* m_conn{nullptr};
	bool m_isConnected = false; //是否连接

	friend class DBConnects;
};

class DBConnects
{
public:
	enum ConnGroupType
	{
		SavedConnGroup = 0,
		UnsavedConnGroup
	};
public:
	~DBConnects();

	static DBConnects* getInstance();

	DBConnectGroup* getDbConnGroup(const ConnectionInfo& connInfo, ConnGroupType type);

	//获取全部的组连接名
	QStringList getGroupConnNames(ConnGroupType type) const;

	bool saveGroupConnInfo(ConnGroupType type, const ConnectionInfo& connInfo);

	bool connection(const ConnectionInfo& connInfo, QString &result);

	bool testConnection(const ConnectionInfo& connInfo, QString& result);

	ConnInfo getConnInfoByConnName(ConnGroupType type, const QString& connName);
	
	bool isContainsConnNameInGroups(ConnGroupType type, const QString& connName) const;

	//获取已连接数
	int getConnectedGroupCount(ConnGroupType type);

	//获取总连接数
	int getTotalConnectGroupCount(ConnGroupType type);

	//获取未连接数
	int getUnconnectGroupCount(ConnGroupType type);

	//是否已连接
	bool isConnected(ConnGroupType type, const ConnectionInfo& connInfo) const;

	ConnGroupType getConnGroupType(const ConnectionInfo& connInfo) const;

	bool removeConnGroupInTypeGroup(ConnGroupType type, const ConnectionInfo& connInfo);
protected:
	bool load();
	QVector<DBConnectGroup*> getConnGroupByType(ConnGroupType type) const;
private:
	DBConnects();

	QVector<DBConnectGroup*> m_savedDbConnGroups;
	QVector<DBConnectGroup*> m_unsavedDbConnGroups;

	const QString g_savedConnFileName{ "savedConnections.conf" };
	QString m_filePath{};
};

