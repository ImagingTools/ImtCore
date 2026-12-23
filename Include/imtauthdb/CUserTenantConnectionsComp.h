// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>
#include <QtSql/QSqlRecord>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IUserTenantConnections.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The connections of the users to the organizations and their requests, in two tables of the database of the users
	and the organizations: the lists join the names of the users and the organizations and the bindings of the
	creators in one query. The component creates its tables.
*/
class CUserTenantConnectionsComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IUserTenantConnections
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CUserTenantConnectionsComp);
		I_REGISTER_INTERFACE(imtauth::IUserTenantConnections);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the users, the organizations and their bindings", true, "DatabaseEngine");
		I_ASSIGN(m_connectionsTableNameAttrPtr, "ConnectionsTableName", "Table of the connections", true, "UserTenantConnections");
		I_ASSIGN(m_requestsTableNameAttrPtr, "RequestsTableName", "Table of the connection requests", true, "UserTenantConnectionRequests");
		I_ASSIGN(m_usersTableNameAttrPtr, "UsersTableName", "Table of the users", true, "Users");
		I_ASSIGN(m_tenantsTableNameAttrPtr, "TenantsTableName", "Table of the organizations", true, "Tenants");
		I_ASSIGN(m_bindingsTableNameAttrPtr, "BindingsTableName", "Table of the tenant bindings, holding the organization that created a user", true, "TenantEntityBindings");
		I_ASSIGN(m_creatorBindingEntityTypeAttrPtr, "CreatorBindingEntityType", "Entity type of the bindings of the creating organization, as the users delegate writes them", true, "CreatedUsers");
	I_END_COMPONENT;

	/**
		The statements that create the tables and their indexes, for a database of this driver.
	*/
	static QStringList GetTableStatements(const QString& connectionsTableName, const QString& requestsTableName, const QByteArray& driverId);
	static QStringList GetConnectionsTableStatements(const QString& connectionsTableName, const QByteArray& driverId);
	static QStringList GetRequestsTableStatements(const QString& requestsTableName, const QByteArray& driverId);

	// reimplemented (imtauth::IUserTenantConnections)
	virtual bool AddRequest(imtauth::UserConnectionRequest& request, bool& isDuplicate) override;
	virtual bool GetRequest(const QByteArray& requestId, imtauth::UserConnectionRequest& request, bool& isFound) const override;
	virtual bool CloseRequest(
				const QByteArray& requestId,
				imtauth::UserConnectionRequest::Status status,
				const QByteArray& respondedByUserId,
				bool& isClosed) override;
	virtual bool CountPendingRequests(
				const QByteArray& tenantId,
				const QByteArray& userId,
				imtauth::UserConnectionRequest::Direction direction,
				int& count) const override;
	virtual bool ListRequests(const imtauth::UserConnectionRequestListRequest& request, imtauth::UserConnectionRequestPage& page) const override;
	virtual bool Connect(
				const QByteArray& tenantId,
				const QByteArray& userId,
				imtauth::UserConnection::Channel channel,
				const QByteArray& connectedByUserId,
				bool& isNew) override;
	virtual bool Disconnect(const QByteArray& tenantId, const QByteArray& userId, bool& isRemoved) override;
	virtual bool FindConnection(
				const QByteArray& tenantId,
				const QByteArray& userId,
				bool& isConnected,
				imtauth::UserConnection::Channel& channel) const override;
	virtual bool ListConnections(const imtauth::UserConnectionListRequest& request, imtauth::UserConnectionPage& page) const override;
	virtual bool FindUser(const QString& identifier, QByteArray& userId) const override;

private:
	bool EnsureTables() const;
	/**
		The invitations sent by an identifier of the user before it had one, made its own: it sees and answers them.
	*/
	bool TakeInvitations(const QByteArray& userId) const;
	bool Exec(const QString& statement, int* affectedRowsPtr = nullptr) const;
	bool IsCreator(const QByteArray& tenantId, const QByteArray& userId, bool& isCreator) const;
	/// The stored connection of the user to the organization, if any
	bool FindStoredConnection(const QByteArray& tenantId, const QByteArray& userId, bool& isFound, int& channel) const;
	/// The connections of the one side: the stored ones and the bindings of the creator
	QString CreateConnectionsQuery(const imtauth::UserConnectionListRequest& request) const;
	/**
		The users of an organization, the stored connections and the bindings of the creator, each read along the index of
		the names of the users (imtauthdb::UserNameKey) and counted alone.
	*/
	bool ListTenantConnections(const imtauth::UserConnectionListRequest& request, imtauth::UserConnectionPage& page) const;
	/// The connections of an organization of one channel; the columns of the list with SortKey and SortId, the order inside the channel
	QStringList CreateTenantConnectionBranches(const QByteArray& tenantId) const;
	static imtauth::UserConnection ReadConnection(const QSqlRecord& record);
	/// The name of the user or organization of the alias, or the ID column if it has none
	QString NameOrId(const QString& alias, const QString& idColumn) const;
	bool IsPostgres() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_connectionsTableNameAttrPtr);
	I_ATTR(QByteArray, m_requestsTableNameAttrPtr);
	I_ATTR(QByteArray, m_usersTableNameAttrPtr);
	I_ATTR(QByteArray, m_tenantsTableNameAttrPtr);
	I_ATTR(QByteArray, m_bindingsTableNameAttrPtr);
	I_ATTR(QByteArray, m_creatorBindingEntityTypeAttrPtr);

	mutable QMutex m_tableMutex;
	mutable bool m_areTablesReady = false;

	// A request is closed and a connection made once at a time
	QMutex m_changeMutex;
};


} // namespace imtauthdb


