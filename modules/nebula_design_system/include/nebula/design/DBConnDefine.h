#pragma once
#include <QString>
#include <QUuid>

#define V_UUID "uuid"
#define V_CONNECTIONNAME "connectionName"
#define V_DATABASENAME "databaseName"
#define V_DATABASETYPE "databaseType"
#define V_HOSTNAME "hostName"
#define V_PORT "port"
#define V_USERNAME "username"
#define V_PASSWORD "password"
#define V_SAVEDCONNS "savedConns"

typedef struct ConnectionInfo
{
	QString connectionName{};
	QString databaseName{};
	QString databaseType{};
	QString username{};
	QString password{};
	QString hostName{};
	int		port{ 0 };
	QUuid	uuid;

	bool operator==(const ConnectionInfo& other) const
	{
		if (uuid == other.uuid &&
			username == other.username &&
			password == other.password &&
			hostName == other.hostName &&
			connectionName == other.connectionName &&
			databaseName == other.databaseName &&
			databaseType == other.databaseType &&
			port == other.port)
		{
			return true;
		}
		return false;
	}

	ConnectionInfo& operator=(const ConnectionInfo& other)
	{
		if (this != &other)
		{
			uuid = other.uuid;
			connectionName = other.connectionName;
			databaseName = other.databaseName;
			databaseType = other.databaseType;
			username = other.username;
			password = other.password;
			hostName = other.hostName;
			port = other.port;
		}
		return *this;
	}
}ConnInfo, ConnectionInfo;
