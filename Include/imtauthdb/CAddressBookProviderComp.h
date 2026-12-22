// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IAddressBookProvider.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The address book of an organization read in SQL: its pending requests and its active connections, joined with the
	names of the other organizations, searched, ordered, counted and cut into a portion by the database.
*/
class CAddressBookProviderComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IAddressBookProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CAddressBookProviderComp);
		I_REGISTER_INTERFACE(imtauth::IAddressBookProvider);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the requests, the connections and the organizations", true, "DatabaseEngine");
		I_ASSIGN(m_requestsTableNameAttrPtr, "RequestsTableName", "Table of the connection requests", true, "TenantConnectionRequests");
		I_ASSIGN(m_connectionsTableNameAttrPtr, "ConnectionsTableName", "Table of the connections", true, "TenantConnections");
		I_ASSIGN(m_tenantsTableNameAttrPtr, "TenantsTableName", "Table of the organizations", true, "Tenants");
	I_END_COMPONENT;

	// reimplemented (imtauth::IAddressBookProvider)
	virtual bool ListAddressBook(const imtauth::AddressBookListRequest& request, imtauth::AddressBookPage& page) const override;

private:
	// The rows of the organization, before the search: the columns Kind, RequestId, ConnectionId, PartnerId,
	// PartnerName, Message, Since
	QString CreateRowsQuery(const QByteArray& tenantId) const;
	QString AsText(const QString& column) const;
	QString TableName(const QByteArray& tableName) const;
	bool IsPostgres() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_requestsTableNameAttrPtr);
	I_ATTR(QByteArray, m_connectionsTableNameAttrPtr);
	I_ATTR(QByteArray, m_tenantsTableNameAttrPtr);
};


} // namespace imtauthdb


