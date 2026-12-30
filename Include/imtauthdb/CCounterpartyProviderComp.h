// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/ICounterpartyProvider.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The counterparties of an organization, counted in the database of the contracts: one query groups the other parties of
	its contracts by organization, searches, counts and cuts the portion; one more marks the ones of its address book.
	The contracts count by the state stored with them.
*/
class CCounterpartyProviderComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::ICounterpartyProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CCounterpartyProviderComp);
		I_REGISTER_INTERFACE(imtauth::ICounterpartyProvider);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the contracts, the connections and the organizations", true, "DatabaseEngine");
		I_ASSIGN(m_contractsTableNameAttrPtr, "ContractsTableName", "Table of the contracts", true, "TenantContracts");
		I_ASSIGN(m_partiesTableNameAttrPtr, "PartiesTableName", "Table of the parties of the contracts", true, "TenantContractParties");
		I_ASSIGN(m_connectionsTableNameAttrPtr, "ConnectionsTableName", "Table of the address books", true, "TenantConnections");
		I_ASSIGN(m_tenantsTableNameAttrPtr, "TenantsTableName", "Table of the organizations", true, "Tenants");
	I_END_COMPONENT;

	// reimplemented (imtauth::ICounterpartyProvider)
	virtual bool ListCounterparties(const imtauth::CounterpartyListRequest& request, imtauth::CounterpartyPage& page) const override;

private:
	/**
		Marks the counterparties of the page that are in the address book of the organization.
	*/
	bool MarkAddressBook(const QByteArray& tenantId, QList<imtauth::Counterparty>& counterparties) const;
	bool IsPostgres() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_contractsTableNameAttrPtr);
	I_ATTR(QByteArray, m_partiesTableNameAttrPtr);
	I_ATTR(QByteArray, m_connectionsTableNameAttrPtr);
	I_ATTR(QByteArray, m_tenantsTableNameAttrPtr);
};


} // namespace imtauthdb


