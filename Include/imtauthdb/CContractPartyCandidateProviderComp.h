// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IContractPartyCandidateProvider.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The candidates for the parties of a contract, read in two queries of the database of the contracts:
	the partners of the organization from the indexes of the connections and of the contract parties,
	then a portion of them, searched by name, from the table of the organizations.
	Neither the documents of the contracts nor all organizations are read.

	The contracts count by the state stored with them: a contract that ended since it was last written still counts until
	it is written again.
*/
class CContractPartyCandidateProviderComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IContractPartyCandidateProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CContractPartyCandidateProviderComp);
		I_REGISTER_INTERFACE(imtauth::IContractPartyCandidateProvider);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the contracts, the connections and the organizations", true, "DatabaseEngine");
		I_ASSIGN(m_contractsTableNameAttrPtr, "ContractsTableName", "Table of the contracts", true, "TenantContracts");
		I_ASSIGN(m_partiesTableNameAttrPtr, "PartiesTableName", "Table of the parties of the contracts", true, "TenantContractParties");
		I_ASSIGN(m_connectionsTableNameAttrPtr, "ConnectionsTableName", "Table of the address books", true, "TenantConnections");
		I_ASSIGN(m_tenantsTableNameAttrPtr, "TenantsTableName", "Table of the organizations", true, "Tenants");
	I_END_COMPONENT;

	// reimplemented (imtauth::IContractPartyCandidateProvider)
	virtual bool ListPartyCandidates(const imtauth::ContractPartyCandidateListRequest& request, imtauth::ContractPartyCandidatePage& page) const override;

private:
	/**
		The partners of the organization: true for the ones of its address book.
	*/
	bool ReadPartners(const QByteArray& tenantId, const QByteArray& productId, QHash<QByteArray, bool>& partners) const;
	bool IsPostgres() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_contractsTableNameAttrPtr);
	I_ATTR(QByteArray, m_partiesTableNameAttrPtr);
	I_ATTR(QByteArray, m_connectionsTableNameAttrPtr);
	I_ATTR(QByteArray, m_tenantsTableNameAttrPtr);
};


} // namespace imtauthdb


