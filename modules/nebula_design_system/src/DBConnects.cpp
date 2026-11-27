#include "nebula/design/DBConnects.h"
#include <QFile>
#include <QDebug>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QVariant>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dpapi.h>
#endif

namespace {

QString escapeSqlLiteral(const QString& value)
{
	QString escaped = value;
	escaped.replace('\'', "''");
	return escaped;
}

QString escapeSqlIdentifier(const QString& value)
{
	QString escaped = value;
	if (escaped.startsWith('`') && escaped.endsWith('`') && escaped.size() >= 2)
	{
		escaped = escaped.mid(1, escaped.size() - 2);
	}
	escaped.replace('`', "``");
	return escaped;
}

QString protectSavedPassword(const QString& password)
{
	if (password.isEmpty() || password.startsWith("dpapi:"))
	{
		return password;
	}

#ifdef Q_OS_WIN
	DATA_BLOB input{};
	input.pbData = reinterpret_cast<BYTE*>(const_cast<ushort*>(password.utf16()));
	input.cbData = static_cast<DWORD>(password.size() * sizeof(ushort));

	DATA_BLOB output{};
	if (CryptProtectData(&input, L"QDTS saved connection credential", nullptr,
		nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
	{
		const QByteArray encrypted(reinterpret_cast<const char*>(output.pbData),
			static_cast<int>(output.cbData));
		SecureZeroMemory(output.pbData, output.cbData);
		LocalFree(output.pbData);
		return QStringLiteral("dpapi:") +
			QString::fromLatin1(encrypted.toBase64());
	}

	qWarning() << "DPAPI encryption failed; storing the credential as plain text.";
#endif

	return QStringLiteral("plain:") + password;
}

QString revealSavedPassword(const QString& storedPassword)
{
	if (storedPassword.startsWith("plain:"))
	{
		return storedPassword.mid(6);
	}
	if (!storedPassword.startsWith("dpapi:"))
	{
		// 兼容旧版本直接存储明文密码的配置。
		return storedPassword;
	}

#ifdef Q_OS_WIN
	const QByteArray encrypted = QByteArray::fromBase64(storedPassword.mid(6).toLatin1());
	DATA_BLOB input{};
	input.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(encrypted.constData()));
	input.cbData = static_cast<DWORD>(encrypted.size());

	DATA_BLOB output{};
	LPWSTR description = nullptr;
	if (!CryptUnprotectData(&input, &description, nullptr, nullptr, nullptr,
		CRYPTPROTECT_UI_FORBIDDEN, &output))
	{
		qWarning() << "DPAPI decryption failed for a saved connection.";
		return QString();
	}

	const QString password = QString::fromWCharArray(
		reinterpret_cast<const wchar_t*>(output.pbData),
		static_cast<int>(output.cbData / sizeof(wchar_t)));
	SecureZeroMemory(output.pbData, output.cbData);
	LocalFree(output.pbData);
	if (description)
	{
		LocalFree(description);
	}
	return password;
#else
	return QString();
#endif
}

}

ConnObj::ConnObj(const ConnectionInfo& connInfo)
	:m_ConnInfo(connInfo)
{
}

ConnObj::~ConnObj()
{
}

QSqlDatabase ConnObj::connection()
{
	QSqlDatabase db;
	if (QSqlDatabase::contains(m_ConnInfo.connectionName))
	{
		db = QSqlDatabase::database(m_ConnInfo.connectionName, false);
	}
	else
	{
		db = QSqlDatabase::addDatabase(m_ConnInfo.databaseType, m_ConnInfo.connectionName);
	}

	if (!db.isValid())
	{
		setLastError(QString(u8"数据库驱动无效：%1").arg(m_ConnInfo.databaseType));
		return QSqlDatabase();
	}

	db.setHostName(m_ConnInfo.hostName);
	db.setDatabaseName(m_ConnInfo.databaseName);
	db.setUserName(m_ConnInfo.username);
	db.setPassword(m_ConnInfo.password);
	db.setPort(m_ConnInfo.port);

	// MySQL 专用参数不能传给 SQLite。
	if (m_ConnInfo.databaseType.compare("QMYSQL", Qt::CaseInsensitive) == 0)
	{
		db.setConnectOptions("MYSQL_OPT_RECONNECT=2;MYSQL_OPT_CONNECT_TIMEOUT=5");
	}

	if (!db.isOpen() && !db.open())
	{
		setLastError(QString(u8"数据库连接失败：%1").arg(db.lastError().text()));
		qDebug() << lastError();
		return QSqlDatabase();
	}

	setLastError(QString());
	return db;
}

QSqlDatabase ConnObj::getDB()
{
	if (QSqlDatabase::contains(m_ConnInfo.connectionName))
	{
		QSqlDatabase db = QSqlDatabase::database(m_ConnInfo.connectionName);
		return db;
	}
	return QSqlDatabase();
}

bool ConnObj::testConnection()
{
	const QString connectionName =
		QString("__qdts_test_%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
	bool success = false;
	{
		QSqlDatabase testDb = QSqlDatabase::addDatabase(m_ConnInfo.databaseType, connectionName);
		testDb.setDatabaseName(m_ConnInfo.databaseName);
		testDb.setHostName(m_ConnInfo.hostName);
		testDb.setUserName(m_ConnInfo.username);
		testDb.setPassword(m_ConnInfo.password);
		testDb.setPort(m_ConnInfo.port);
		if (m_ConnInfo.databaseType.compare("QMYSQL", Qt::CaseInsensitive) == 0)
		{
			testDb.setConnectOptions("MYSQL_OPT_CONNECT_TIMEOUT=5");
		}

		if (!testDb.isValid())
		{
			setLastError(QString(u8"数据库驱动无效：%1").arg(m_ConnInfo.databaseType));
		}
		else if (!testDb.open())
		{
			setLastError(QString(u8"连接失败：%1").arg(testDb.lastError().text()));
		}
		else
		{
			QSqlQuery query(testDb);
			if (!query.exec("SELECT 1;"))
			{
				setLastError(QString(u8"连接测试失败：%1").arg(query.lastError().text()));
			}
			else
			{
				setLastError(QString());
				success = true;
			}
		}
		testDb.close();
	}
	QSqlDatabase::removeDatabase(connectionName);
	return success;
}

const ConnectionInfo& ConnObj::connInfo() const
{
	return m_ConnInfo;
}

bool ConnObj::exec(const QString& sql)
{
	QSqlDatabase conn = getDB();
	if (!conn.isValid())
	{
		setLastError(u8"数据库连接不存在");
		return false;
	}
	if (!conn.isOpen() && !conn.open())
	{
		setLastError(QString(u8"数据库重新连接失败：%1").arg(conn.lastError().text()));
		return false;
	}

	QSqlQuery query = conn.exec(sql);
	if (query.lastError().isValid())
	{
		m_lassError = "Sql error:" + query.lastError().text();
		qDebug() << m_lassError;
		return false;
	}

	return true;
}

QSqlQuery ConnObj::execQuery(const QString& sql)
{
	QSqlDatabase conn = getDB();
	if (!conn.isValid())
	{
		setLastError(u8"数据库连接不存在");
		return QSqlQuery();
	}
	if (!conn.isOpen() && !conn.open())
	{
		setLastError(QString(u8"数据库重新连接失败：%1").arg(conn.lastError().text()));
		return QSqlQuery();
	}

	QSqlQuery query = conn.exec(sql);
	if (query.lastError().isValid())
	{
		m_lassError = "Sql error:" + query.lastError().text();
		qDebug() << m_lassError;
		return QSqlQuery();
	}

	return query;
}

bool ConnObj::queryColumn(const QString& sql, QVariantList& columnData)
{
	QSqlQuery query = execQuery(sql);
	if (!query.isActive() || query.lastError().isValid())
	{
		m_lassError = u8"查询一列数据执行失败：" + m_lassError;
		return false;
	}

	while (query.next())
		columnData << query.value(0);
	return true;
}

QString ConnObj::lastError() const
{
	return m_lassError;
}

bool ConnObj::querySingle(const QString& strSql, QVariant& singleData)
{
	QSqlQuery query = execQuery(strSql);
	if (!query.isActive() || query.lastError().isValid())
	{
		QString error = u8"查询单个数据执行失败：" + lastError();
		setLastError(error);
		return false;
	}
	if (query.next())
	{
		singleData = query.value(0);
	}
	return true;
}

bool ConnObj::queryContainsInDB(const QString& dbName, const QString& tableName)
{
	const QString queryStr = QString(
		"SELECT * FROM INFORMATION_SCHEMA.`TABLES` WHERE table_schema = '%1' AND table_name = '%2';")
		.arg(escapeSqlLiteral(dbName), escapeSqlLiteral(tableName));

	QVariant tmp_value{};
	if (!querySingle(queryStr, tmp_value))
	{
		QString errorInfo = QString(u8"查询在指定数据库[%1]中是否包括数据表[%2]失败：%3").arg(dbName).arg(tableName).arg(lastError());
		setLastError(errorInfo);
		return false;
	}
	QString firstV = tmp_value.toString();
	return !firstV.isEmpty();
}

bool ConnObj::queryTableFieldNames(const QString& tableName, QStringList& fieldNames)
{
	const QString table = escapeSqlIdentifier(tableName);

	QString columnNameQueryStr = QString("SHOW COLUMNS FROM `%1`").arg(table);
	QSqlQuery query = execQuery(columnNameQueryStr);
	if (!query.isActive() || query.lastError().isValid())
	{
		QString errorInfo = QString(u8"Query(%1) failed:%2").arg(columnNameQueryStr).arg(lastError());
		return false;
	}

	//针对时序数据库的时间列进行处理，把时间字段的类型转换为"CHAR(26)"以能显示精度在微秒的时间戳
	while (query.next())
	{
		fieldNames.push_back(QString("%1").arg(query.value(0).toString()));
	}
	return true;
}

bool ConnObj::queryTableFieldNamesToTimeSelectStr(const QString& tableName, QString& fieldNames)
{
	if (!getTableFieldNamesToTimeStr(tableName, fieldNames))
	{
		QString error = QString(u8"表[%1],获取重设了time的类型为CHAR(26)后，再将其他字段名拼接起来的用于查询的字符串失败,").arg(tableName) + lastError();
		setLastError(error);
		return false;
	}
	fieldNames = QString("SELECT %1 FROM `%2`")
		.arg(fieldNames, escapeSqlIdentifier(tableName));
	return true;
}

bool ConnObj::getTableFieldNamesToTimeStr(const QString& tableName, QString& fieldNames)
{
	QStringList fieldNameList;
	if (!queryTableFieldNames(tableName, fieldNameList))
	{
		QString error = QString(u8"获取表[%1]中所有字段名失败,").arg(tableName) + lastError();
		setLastError(error);
		return false;
	}
	if (fieldNameList.isEmpty())
	{
		qDebug() << QString(u8"该连接【%1】的数据库【%2】下的表【%3】无字段！").arg(m_ConnInfo.connectionName).arg(m_ConnInfo.databaseName).arg(tableName);
		return true;
	}
	QString firstColName = fieldNameList.takeFirst();
	//如果不是时序数据库的就直接全部查询
	if (fieldNameList.isEmpty() || !firstColName.contains("time", Qt::CaseInsensitive))
	{
		QString error = QString(u8"第一个字段不是time,表[%1]不是时序数据库的表,").arg(tableName) + lastError();
		setLastError(error);
		return false;
	}

	m_tmp_firstColName = firstColName;

	//针对时序数据库的时间列进行处理，把时间字段的类型转换为"CHAR(26)"以能显示精度在微秒的时间戳
	for (const auto& s : fieldNameList)
	{
		fieldNames.append(QString(", `%1`").arg(escapeSqlIdentifier(s)));
	}
	const QString escapedFirstColumn = escapeSqlIdentifier(firstColName);
	fieldNames = QString("CAST(`%1` AS CHAR(26)) AS `%1` %2")
		.arg(escapedFirstColumn, fieldNames);
	return true;
}

bool ConnObj::getTimeRangeQueryStr(const QString& tableName, const QPair<QString, QString>& timeRange, QString& queryStr)
{
	QString  fieldNames{};
	if (!getTableFieldNamesToTimeStr(tableName, fieldNames))
	{
		QString errorinfo = QString(u8"表[%1],获取时间范围查询的查询字符串失败,").arg(tableName) + lastError();
		setLastError(errorinfo);
		return false;
	}
	//SELECT * FROM `zys-2348` WHERE TIME BETWEEN '2024-01-01 00:00:34.150000' AND '2024-01-01 00:00:34.161000'
	const QString table = escapeSqlIdentifier(tableName);
	queryStr = QString("SELECT %1 FROM `%2` WHERE %5 BETWEEN '%3' AND '%4'")
		.arg(fieldNames)
		.arg(table)
		.arg(escapeSqlLiteral(timeRange.first))
		.arg(escapeSqlLiteral(timeRange.second))
		.arg(escapeSqlIdentifier(m_tmp_firstColName));
	return true;
}

bool ConnObj::getSingleFieldQueryStr(const QString& tableName, const QString& needStr, QString& queryStr)
{
	QString  fieldNames{};
	if (!getTableFieldNamesToTimeStr(tableName, fieldNames))
	{
		QString errorinfo = QString(u8"表[%1],获取单字段查询的查询字符串失败,").arg(tableName) + lastError();
		setLastError(errorinfo);
		return false;
	}
	//SELECT * FROM `zys-2348` WHERE `field2` > '2'
	const QString table = escapeSqlIdentifier(tableName);
	queryStr = QString("SELECT %1 FROM `%2` WHERE %3")
		.arg(fieldNames)
		.arg(table)
		.arg(needStr);
	return true;
}

bool ConnObj::getTagQueryStr(const QString& tableName, const QString& tagQueryNeedStr, QString& queryStr)
{
	QString  fieldNames{};
	if (!getTableFieldNamesToTimeStr(tableName, fieldNames))
	{
		QString errorinfo = QString(u8"表[%1],获取标签查询的查询字符串失败,").arg(tableName) + lastError();
		setLastError(errorinfo);
		return false;
	}
	//SELECT * FROM `zys-2348` WHERE 'field2' > '2' AND 'field3' > '1'
	const QString table = escapeSqlIdentifier(tableName);
	queryStr = QString("SELECT %1 FROM `%2` WHERE %3")
		.arg(fieldNames)
		.arg(table)
		.arg(tagQueryNeedStr);
	return true;
}

bool ConnObj::timeRangeAndSingleFieldQueryStr(const QString& tableName, const QPair<QString, QString>& timeRange, const QString& needStr, QString& queryStr)
{
	QString  fieldNames{};
	if (!getTableFieldNamesToTimeStr(tableName, fieldNames))
	{
		QString errorinfo = QString(u8"表[%1],获取时间范围+单字段查询的查询字符串失败,").arg(tableName) + lastError();
		return false;
	}
	//SELECT * FROM `zys-2348` WHERE TIME BETWEEN '2024-01-01 00:00:34.150000' AND '2024-01-01 00:00:34.161000' AND `field2` > '2'
	const QString table = escapeSqlIdentifier(tableName);
	queryStr = QString("SELECT %1 FROM `%2` WHERE %6 BETWEEN '%3' AND '%4' AND %5")
		.arg(fieldNames)
		.arg(table)
		.arg(escapeSqlLiteral(timeRange.first))
		.arg(escapeSqlLiteral(timeRange.second))
		.arg(needStr)
		.arg(escapeSqlIdentifier(m_tmp_firstColName));
	return true;
}

bool ConnObj::timeRangeAndTagQueryStr(const QString& tableName, const QPair<QString, QString>& timeRange, const QString& tagQueryNeedStr, QString& queryStr)
{
	QString  fieldNames{};
	if (!getTableFieldNamesToTimeStr(tableName, fieldNames))
	{
		QString errorinfo = QString(u8"表[%1],获取时间范围+标签查询的查询字符串失败,").arg(tableName) + lastError();
		return false;
	}
	//SELECT * FROM `zys-2348` WHERE TIME BETWEEN '2024-01-01 00:00:34.150000' AND '2024-01-01 00:00:34.161000' AND `field2` > '2'
	const QString table = escapeSqlIdentifier(tableName);
	queryStr = QString("SELECT %1 FROM `%2` WHERE %6 BETWEEN '%3' AND '%4' AND %5")
		.arg(fieldNames)
		.arg(table)
		.arg(escapeSqlLiteral(timeRange.first))
		.arg(escapeSqlLiteral(timeRange.second))
		.arg(tagQueryNeedStr)
		.arg(escapeSqlIdentifier(m_tmp_firstColName));
	return true;
}

bool ConnObj::tagAndSingleFieldQueryStr(const QString& tableName, const QString& tagQueryNeedStr, const QString& needStr, QString& queryStr)
{
	QString  fieldNames{};
	if (!getTableFieldNamesToTimeStr(tableName, fieldNames))
	{
		QString errorinfo = QString(u8"表[%1],获取标签+单字段查询的查询字符串失败,").arg(tableName) + lastError();
		return false;
	}
	//SELECT * FROM `zys-2348` WHERE  `field1` > '1' AND `field2` > '2'
	const QString table = escapeSqlIdentifier(tableName);
	queryStr = QString("SELECT %1 FROM `%2` WHERE %3 AND %4")
		.arg(fieldNames)
		.arg(table)
		.arg(tagQueryNeedStr)
		.arg(needStr);
	return true;
}

bool ConnObj::timeRangeAndTagAndSingleFieldQueryStr(const QString& tableName, const QPair<QString, QString>& timeRange, const QString& tagQueryNeedStr, const QString& needStr, QString& queryStr)
{
	QString  fieldNames{};
	if (!getTableFieldNamesToTimeStr(tableName, fieldNames))
	{
		QString errorinfo = QString(u8"表[%1],获取时间范围+标签+单字段查询的查询字符串失败,").arg(tableName) + lastError();
		return false;
	}
	const QString table = escapeSqlIdentifier(tableName);
	queryStr = QString("SELECT %1 FROM `%2` WHERE %7 BETWEEN '%3' AND '%4' AND %5 AND %6")
		.arg(fieldNames)
		.arg(table)
		.arg(escapeSqlLiteral(timeRange.first))
		.arg(escapeSqlLiteral(timeRange.second))
		.arg(needStr)
		.arg(tagQueryNeedStr)
		.arg(escapeSqlIdentifier(m_tmp_firstColName));
	return true;
}

bool ConnObj::getTagNames(const QString& tableName, QStringList& tagNames)
{
	const QString table = escapeSqlIdentifier(tableName);

	QString tagNameQueryStr = QString("SELECT fieldname,tags FROM v$COLUMN WHERE objectname = '%1' AND Tags = 'YES'").arg(table);
	QSqlQuery query = execQuery(tagNameQueryStr);
	if (!query.isActive() || query.lastError().isValid())
	{
		QString errorInfo = QString(u8"获取表[%1]中的所有标签名失败:%2").arg(tableName).arg(tagNameQueryStr + lastError());
		setLastError(errorInfo);
		return false;
	}

	while (query.next())
	{
		tagNames.push_back(query.value(0).toString());
	}
	return true;
}

bool ConnObj::getAllDBNameInConnectName(const QString& connectName, QMultiMap<QString, QString>& dbNames2TableNames)
{
	//1、获取全部数据库名
	QString queryStr("SELECT SCHEMA_NAME FROM INFORMATION_SCHEMA.`SCHEMATA`;");
	QVariantList dbNames{};
	if (!queryColumn(queryStr, dbNames))
	{
		QString errorInfo = QString(u8"获取连接[%1]下的所有数据库名失败:%2").arg(connectName).arg(lastError());
		setLastError(errorInfo);
		return false;
	}
	else
	{
		dbNames.removeOne("information_schema");
		dbNames.removeOne("performance_schema");
		dbNames.removeOne("Sys");
	}
	//2、获取数据库对应的表名
	for (auto dbName : dbNames)
	{
		QVariantList tables{};
		QString db_name = dbName.toString();
		QString queryStr2 = QString(
			"SELECT TABLE_NAME FROM INFORMATION_SCHEMA.`TABLES` WHERE TABLE_SCHEMA = '%1' AND TABLE_TYPE = 'BASE TABLE';")
			.arg(escapeSqlLiteral(db_name));
		if (!queryColumn(queryStr2, tables))
		{
			QString errorInfo = QString(u8"获取连接[%1]下的所有数据库名失败:%2").arg(connectName).arg(lastError());
			setLastError(errorInfo);
			return false;
		}
		else
		{
			if (tables.isEmpty())
			{
				dbNames2TableNames.insert(db_name, "");
			}
			else
			{
				for (auto table : tables)
				{
					QString tableName = table.toString();
					dbNames2TableNames.insert(db_name, tableName);
				}
			}
		}
	}

	return true;
}

bool ConnObj::getTableDataTotalRowCount(const QString& tableName, int& count)
{
	const QString table = escapeSqlIdentifier(tableName);

	QString queryStr = QString("SELECT COUNT(*) FROM `%1`").arg(table);
	QVariant tmp_value{ 0 };
	if (!querySingle(queryStr, tmp_value))
	{
		QString errorInfo = QString(u8"获取表[%1]总行数失败:%2").arg(table).arg(lastError());
		setLastError(errorInfo);
		return false;
	}
	count = tmp_value.toInt();
	return true;
}

bool ConnObj::getTableDataTotalRowCount(const QString& tableName, int& count, const QString& condition)
{
	const QString table = escapeSqlIdentifier(tableName);

	if (condition.isEmpty())
	{
		QString errorInfo = QString(u8"条件[%1]为空,获取表[%2]总行数失败！").arg(condition).arg(table);
		return false;
	}

	QString queryStr = QString("SELECT COUNT(*) FROM `%1` WHERE %2").arg(table).arg(condition);
	QVariant tmp_value{ 0 };
	if (!querySingle(queryStr, tmp_value))
	{
		QString errorInfo = QString(u8"根据条件[%1],获取表[%2]总行数失败:%3").arg(condition).arg(table).arg(lastError());
		setLastError(errorInfo);
		return false;
	}
	count = tmp_value.toInt();
	return true;
}

void ConnObj::setLastError(const QString& error)
{
	m_lassError = error;
}

void ConnObj::generateUuid()
{
	m_ConnInfo.uuid = QUuid::createUuid();
}

void ConnObj::closeConnection()
{
	if (QSqlDatabase::contains(m_ConnInfo.connectionName))
	{
		{
			QSqlDatabase db = QSqlDatabase::database(m_ConnInfo.connectionName, false);
			if (db.isValid())
			{
				db.close();
			}
		}
		QSqlDatabase::removeDatabase(m_ConnInfo.connectionName);
	}
}

bool ConnObj::reConnection()
{
	QSqlDatabase db = getDB();
	if (db.isValid() && db.isOpen())
	{
		return true;
	}
	closeConnection();
	return connection().isOpen();
}

bool ConnObj::setConnInfo(const ConnectionInfo& connInfo)
{
	if (getDB().isOpen())
	{
		setLastError(u8"该连接已连接无法修改连接信息，请断开连接后重试！");
		return false;
	}
	m_ConnInfo = connInfo;
	return true;
}

//////////////////////////////////////////////////////////////////////////////
ConnMember::ConnMember(const QString& groupConnName, const ConnectionInfo& connInfo)
	:m_groupConnName(groupConnName),
	ConnObj(connInfo)
{
}

ConnMember::~ConnMember()
{
}

QVariantList ConnMember::allTableNames()
{
	QVariantList tableNames;
	if (!getAllTableNamesInDb(tableNames))
	{
		return QVariantList();
	}
	return tableNames;
}

QString ConnMember::groupConnName() const
{
	return m_groupConnName;
}

bool ConnMember::getAllTableNamesInDb(QVariantList& tableNames)
{
	QString db_name = m_ConnInfo.databaseName;
	QString queryStr = QString(
		"SELECT TABLE_NAME FROM INFORMATION_SCHEMA.`TABLES` WHERE TABLE_SCHEMA = '%1' AND TABLE_TYPE = 'BASE TABLE';")
		.arg(escapeSqlLiteral(db_name));
	if (!queryColumn(queryStr, tableNames))
	{
		QString errorInfo = QString(u8"获取连接[%1]下的所有数据库名失败:%2").arg(m_ConnInfo.connectionName).arg(lastError());
		setLastError(errorInfo);
		return false;
	}
	return true;
}

//////////////////////////////////////////////////////////////////////////////
DBConnectGroup::DBConnectGroup(const ConnectionInfo& connInfo)
{
	m_conn = new ConnObj(connInfo);
}

DBConnectGroup::~DBConnectGroup()
{
	cleanMember();
	if (m_conn)
	{
		m_conn->closeConnection();
		delete m_conn;
	}
}

ConnectionInfo DBConnectGroup::connGroupInfo() const
{
	return m_conn->connInfo();
}

QString DBConnectGroup::lastError() const
{
	return m_conn->lastError();
}

QSqlDatabase DBConnectGroup::connection()
{
	QSqlDatabase db = m_conn->connection();
	m_isConnected = db.isOpen();
	return db;
}

void DBConnectGroup::setConnected(bool connected)
{
	m_isConnected = connected;
}

bool DBConnectGroup::isConnected() const
{
	return m_isConnected;
}

void DBConnectGroup::closeGroupConn()
{
	m_conn->closeConnection();
	cleanMember();
	m_isConnected = false;
}

QVariantList DBConnectGroup::allDbNames()
{
	QVariantList dbNames;
	if (!getAllDbNamesInConn(dbNames))
	{
		return QVariantList();
	}
	return dbNames;
}

QMap<QString, QVariantList> DBConnectGroup::getDbName2TableNamesMap()
{
	QMap<QString, QVariantList> map;
	for (ConnMember* connMember : m_connMembers)
	{
		QString dbName = connMember->connInfo().databaseName;
		if (!dbName.isEmpty())
		{
			const QVariantList & tableNames = connMember->allTableNames();
			map[dbName] = tableNames;
		}
	}
	return map;
}

ConnMember* DBConnectGroup::getConnMember(const QString& dbName, const QString& tableName)
{
	for (ConnMember* connMember : m_connMembers)
	{
		if (connMember->connInfo().databaseName != dbName)
		{
			continue;
		}

		const QVariantList tableNames = connMember->allTableNames();
		if (!tableNames.isEmpty() && tableNames.contains(tableName))
		{
			return connMember;
		}
	}
	return nullptr;
}

bool DBConnectGroup::generateMembers()
{
	cleanMember();

	QVariantList dbNames = allDbNames();
	if (dbNames.isEmpty())
	{
		qDebug() << lastError();
		return false;
	}

	//过滤一些数据库名
	{
		dbNames.removeOne("information_schema");
		dbNames.removeOne("performance_schema");
		dbNames.removeOne("Sys");
	}

	//生成成员
	int dbNameCount = dbNames.size();
	for (int i = 0; i < dbNameCount; ++i)
	{
		QString dbName = dbNames.at(i).toString();
		const QString& newMemberGroupConnName = m_conn->connInfo().connectionName;
		QString newMemberConnName = QString("%1_%2_%3").arg(newMemberGroupConnName).arg(g_memberSubName).arg(i);
		ConnectionInfo newMemberConnInfo = m_conn->connInfo();
		newMemberConnInfo.connectionName = newMemberConnName;
		newMemberConnInfo.databaseName = dbName;

		if (!isContains(newMemberGroupConnName, newMemberConnInfo))
		{
			ConnMember* newConnMember = new ConnMember(newMemberGroupConnName, newMemberConnInfo);
			newConnMember->connection();
			m_connMembers.push_back(newConnMember);
		}
	}

	return true;
}

bool DBConnectGroup::setConnInfo(const ConnectionInfo& connInfo)
{
	return m_conn->setConnInfo(connInfo);
}

bool DBConnectGroup::getAllDbNamesInConn(QVariantList& dbNames)
{
	QString queryStr("SELECT SCHEMA_NAME FROM INFORMATION_SCHEMA.`SCHEMATA`;");
	if (!m_conn->queryColumn(queryStr, dbNames))
	{
		QString errorInfo = QString(u8"获取连接[%1]下的所有数据库名失败:%2").arg(m_conn->connInfo().connectionName).arg(lastError());
		m_conn->setLastError(errorInfo);
		return false;
	}
	return true;
}

bool DBConnectGroup::isContains(const QString& groupConnName, const ConnectionInfo& memberConnInfo) const
{
	for (ConnMember* connMember : m_connMembers)
	{
		if (connMember->groupConnName() == groupConnName && 
			connMember->connInfo() == memberConnInfo )
		{
			return true;
		}
	}
	return false;
}

void DBConnectGroup::cleanMember()
{
	if (m_connMembers.isEmpty())
	{
		return;
	}
	for (ConnMember* connMember : m_connMembers)
	{
		static_cast<ConnObj*>(connMember)->closeConnection();
		delete connMember;
	}
	m_connMembers.clear();
}

////////////////////////////// DBConnects //////////////////////////
bool DBConnects::saveGroupConnInfo(ConnGroupType type, const ConnectionInfo& connInfo)
{
	switch (type)
	{
	case DBConnects::SavedConnGroup:
	{
		removeConnGroupInTypeGroup(UnsavedConnGroup, connInfo);

		ConnectionInfo tmp_connInfo = connInfo;
		DBConnectGroup* group = getDbConnGroup(tmp_connInfo, DBConnects::SavedConnGroup);
		if (group == nullptr)
		{
			tmp_connInfo.uuid = QUuid::createUuid();
			group = new DBConnectGroup(tmp_connInfo);
			m_savedDbConnGroups.push_back(group);
		}

		if (!group->setConnInfo(connInfo))
		{
			qWarning() << __FUNCTION__ << ", failed to update connection:" << group->lastError();
			return false;
		}

		auto getConnInfoJsonMap = [=](const ConnectionInfo & info) {
			QVariantMap map{};
			map[V_UUID] = info.uuid.toString();
			map[V_CONNECTIONNAME] = info.connectionName;
			map[V_DATABASENAME] = info.databaseName;
			map[V_DATABASETYPE] = info.databaseType;
			map[V_HOSTNAME] = info.hostName;
			map[V_PORT] = info.port;
			map[V_USERNAME] = info.username;
			map[V_PASSWORD] = protectSavedPassword(info.password);
			return map;
		};

		QVariantMap savedConnMap{};
		QVariantList infos;
		for (DBConnectGroup* g : m_savedDbConnGroups)
		{
			infos << getConnInfoJsonMap(g->connGroupInfo());
		}
		savedConnMap[V_SAVEDCONNS] = infos;

		QJsonDocument jsonDoc;
		jsonDoc.setObject(QJsonObject::fromVariantMap(savedConnMap));
		QSaveFile file(m_filePath);
		if (!file.open(QIODevice::WriteOnly))
		{
			qWarning() << __FUNCTION__ << ", file open error:" << file.errorString();
			return false;
		}
		const QByteArray data = jsonDoc.toJson();
		if (file.write(data) != data.size())
		{
			qWarning() << __FUNCTION__ << ", file write error:" << file.errorString();
			file.cancelWriting();
			return false;
		}
		if (!file.commit())
		{
			qWarning() << __FUNCTION__ << ", file commit error:" << file.errorString();
			return false;
		}
		QFile::setPermissions(m_filePath, QFile::ReadOwner | QFile::WriteOwner);
		return true;
	}
		break;
	case DBConnects::UnsavedConnGroup:
	{
		removeConnGroupInTypeGroup(SavedConnGroup, connInfo);

		if (!isContainsConnNameInGroups(UnsavedConnGroup,connInfo.connectionName))
		{
			ConnectionInfo tmp_connInfo = connInfo;
			tmp_connInfo.uuid = QUuid::createUuid();
			DBConnectGroup* group = new DBConnectGroup(tmp_connInfo);
			m_unsavedDbConnGroups.push_back(group);
		}
		else
		{
			DBConnectGroup* group = getDbConnGroup(connInfo, UnsavedConnGroup);
			if (!group || !group->setConnInfo(connInfo))
			{
				qWarning() << __FUNCTION__ << ", failed to update unsaved connection";
				return false;
			}
		}
		return true;
	}
		break;
	default:
		break;
	}

	return false;
}

bool DBConnects::connection(const ConnectionInfo& connInfo, QString& result)
{
	DBConnects::ConnGroupType type = getConnGroupType(connInfo);
	DBConnectGroup* group = getDbConnGroup(connInfo, type);
	if (group == nullptr && type == DBConnects::SavedConnGroup)
	{
		result = u8" case1根据连接信息获取组连接失败，无法连接！";
		qDebug() << __FUNCTION__ << result;
		return false;
	}
	else if (group == nullptr && type == DBConnects::UnsavedConnGroup)
	{
		saveGroupConnInfo(UnsavedConnGroup, connInfo);
		group = getDbConnGroup(connInfo, DBConnects::UnsavedConnGroup);
	}

	if (group == nullptr)
	{
		result = u8" case2根据连接信息获取组连接失败，无法连接！";
		qDebug() << __FUNCTION__ << result;
		return false;
	}

	QSqlDatabase db = group->connection();
	if (!db.isOpen())
	{
		result = QString(u8"连接失败：%1").arg(group->lastError());
		qDebug() << __FUNCTION__ << result;
		return false;
	}
	group->generateMembers();
	return true;
}

bool DBConnects::testConnection(const ConnectionInfo& connInfo, QString& result)
{
	ConnObj tester(connInfo);
	const bool ret = tester.testConnection();
	result = tester.lastError();
	return ret;
}

ConnInfo DBConnects::getConnInfoByConnName(ConnGroupType type, const QString& connName)
{
	auto connGroups = getConnGroupByType(type);
	for (DBConnectGroup* group : connGroups)
	{
		ConnInfo connInfo = group->connGroupInfo();
		if (connInfo.connectionName == connName)
		{
			return connInfo;
		}
	}
	return ConnInfo();
}

DBConnects::DBConnects()
{
	m_filePath = QCoreApplication::applicationDirPath() + "/" + g_savedConnFileName;
	load();
}

DBConnects::~DBConnects()
{
	for (DBConnectGroup* group : m_savedDbConnGroups)
	{
		group->closeGroupConn();
		delete group;
	}
	m_savedDbConnGroups.clear();

	for (DBConnectGroup* group : m_unsavedDbConnGroups)
	{
		group->closeGroupConn();
		delete group;
	}
	m_unsavedDbConnGroups.clear();
}

DBConnects* DBConnects::getInstance()
{
	static DBConnects conns;
	return &conns;
}

DBConnectGroup* DBConnects::getDbConnGroup(const ConnectionInfo& connInfo, ConnGroupType type)
{
	QVector<DBConnectGroup*> connGroups = getConnGroupByType(type);

	DBConnectGroup* group = nullptr;
	for (DBConnectGroup* g : connGroups)
	{
		//if (g->connInfo() == connInfo)
		if (g->connGroupInfo().connectionName == connInfo.connectionName) // TODO：暂时用连接名一致的判断来获取
		{
			group = g;
			break;
		}
	}
	return group;
}

QStringList DBConnects::getGroupConnNames(ConnGroupType type) const
{
	QVector<DBConnectGroup*> connGroups = getConnGroupByType(type);

	QStringList names{};
	for (DBConnectGroup* g : connGroups)
	{
		names << g->connGroupInfo().connectionName;
	}
	return names;
}

bool DBConnects::load()
{
	QFile file(m_filePath);
	if (!file.open(QIODevice::ReadOnly))
	{
		return false;
	}
	QByteArray jsonData = file.readAll();
	file.close();

	QJsonParseError parseError;
	QJsonDocument jsonDoc = QJsonDocument::fromJson(jsonData, &parseError);
	if (parseError.error != QJsonParseError::NoError || !jsonDoc.isObject())
	{
		qWarning() << __FUNCTION__ << ", invalid JSON:" << parseError.errorString();
		return false;
	}
	QJsonObject jsonObj = jsonDoc.object();
	QVariantMap dataMap = jsonObj.toVariantMap();

	QVariantList infos = dataMap[V_SAVEDCONNS].toList();

	for (const auto& i : infos)
	{
		QVariantMap map = i.toMap();
		ConnectionInfo connInfo{};
		connInfo.uuid = map[V_UUID].toString();
		connInfo.connectionName = map[V_CONNECTIONNAME].toString();
		connInfo.databaseName = map[V_DATABASENAME].toString();
		connInfo.databaseType = map[V_DATABASETYPE].toString();
		connInfo.hostName = map[V_HOSTNAME].toString();
		connInfo.port = map[V_PORT].toInt();
		connInfo.username = map[V_USERNAME].toString();
		connInfo.password = revealSavedPassword(map[V_PASSWORD].toString());

		DBConnectGroup *group = new DBConnectGroup(connInfo);
		m_savedDbConnGroups.push_back(group);
	}

	return true;
}

QVector<DBConnectGroup*> DBConnects::getConnGroupByType(ConnGroupType type) const
{
	switch (type)
	{
	case DBConnects::SavedConnGroup:
		return m_savedDbConnGroups;
		break;
	case DBConnects::UnsavedConnGroup:
		return m_unsavedDbConnGroups;
		break;
	default:
		break;
	}
	return QVector<DBConnectGroup*>();
}

bool DBConnects::isContainsConnNameInGroups(ConnGroupType type, const QString& connName) const
{
	auto connGroups = getConnGroupByType(type);
	for (DBConnectGroup* group : connGroups)
	{
		if (group->connGroupInfo().connectionName == connName)
		{
			return true;
		}
	}
	return false;
}

int DBConnects::getConnectedGroupCount(ConnGroupType type)
{
	int count = 0;
	auto connGroups = getConnGroupByType(type);
	for (DBConnectGroup* group : connGroups)
	{
		if (group->isConnected())
		{
			++count;
		}
	}
	return connGroups.size();
}

int DBConnects::getTotalConnectGroupCount(ConnGroupType type)
{
	auto connGroups = getConnGroupByType(type);
	return connGroups.size();
}

int DBConnects::getUnconnectGroupCount(ConnGroupType type)
{
	int count = 0;
	auto connGroups = getConnGroupByType(type);
	for (DBConnectGroup* group : connGroups)
	{
		if (!group->isConnected())
		{
			++count;
		}
	}
	return connGroups.size();
}

bool DBConnects::isConnected(ConnGroupType type, const ConnectionInfo& connInfo) const
{
	auto connGroups = getConnGroupByType(type);
	for (DBConnectGroup* group : connGroups)
	{
		if (group->isConnected() && 
			group->connGroupInfo().connectionName == connInfo.connectionName)
		{
			return true;
		}
	}
	return false;
}

DBConnects::ConnGroupType DBConnects::getConnGroupType(const ConnectionInfo& connInfo) const
{
	return isContainsConnNameInGroups(SavedConnGroup, connInfo.connectionName) ? SavedConnGroup : UnsavedConnGroup;
}

bool DBConnects::removeConnGroupInTypeGroup(ConnGroupType type, const ConnectionInfo& connInfo)
{
	QVector<DBConnectGroup*>& groups =
		type == SavedConnGroup ? m_savedDbConnGroups : m_unsavedDbConnGroups;
	for (int i = 0; i < groups.size(); ++i)
	{
		DBConnectGroup* group = groups.at(i);
		if (group->connGroupInfo().connectionName == connInfo.connectionName)
		{
			group->closeGroupConn();
			delete group;
			groups.removeAt(i);
			return true;
		}
	}
	return false;
}


