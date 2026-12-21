// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IUserContractProvider.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The contracts of a user, read in the database of the contracts: one query collects the contracts of the lists that
	have the user and of the parties that are its groups, keeps the ones of the organizations it belongs to, joins its
	answers, searches, counts and cuts the portion. The contracts count by the state stored with them.
	The lists, the parties, the answers, the memberships and the organizations are in the one database.
*/
class CUserContractProviderComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IUserContractProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CUserContractProviderComp);
		I_REGISTER_INTERFACE(imtauth::IUserContractProvider);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the contracts, the lists, the answers, the memberships and the organizations", true, "DatabaseEngine");
		I_ASSIGN(m_contractsTableNameAttrPtr, "ContractsTableName", "Table of the contracts", true, "TenantContracts");
		I_ASSIGN(m_partiesTableNameAttrPtr, "PartiesTableName", "Table of the parties of the contracts", true, "TenantContractParties");
		I_ASSIGN(m_audienceTableNameAttrPtr, "AudienceTableName", "Table of the users the contracts address", true, "ContractAudience");
		I_ASSIGN(m_acceptancesTableNameAttrPtr, "AcceptancesTableName", "Table of the answers of the users", true, "ContractMemberAcceptances");
		I_ASSIGN(m_membershipsTableNameAttrPtr, "MembershipsTableName", "Table of the memberships", true, "TenantMemberships");
		I_ASSIGN(m_tenantsTableNameAttrPtr, "TenantsTableName", "Table of the organizations: their names and owners", true, "Tenants");
	I_END_COMPONENT;

	// reimplemented (imtauth::IUserContractProvider)
	virtual bool ListUserContracts(const imtauth::UserContractListRequest& request, imtauth::UserContractPage& page) const override;

private:
	/**
		The UUID of an organization from a text column: a text that is no UUID gives none in PostgreSQL, where a cast of
		it would fail the whole query.
	*/
	QString AsTenantId(const QString& textColumn) const;
	bool IsPostgres() const;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_contractsTableNameAttrPtr);
	I_ATTR(QByteArray, m_partiesTableNameAttrPtr);
	I_ATTR(QByteArray, m_audienceTableNameAttrPtr);
	I_ATTR(QByteArray, m_acceptancesTableNameAttrPtr);
	I_ATTR(QByteArray, m_membershipsTableNameAttrPtr);
	I_ATTR(QByteArray, m_tenantsTableNameAttrPtr);
};


} // namespace imtauthdb


