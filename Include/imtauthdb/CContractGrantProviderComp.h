// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IContractGrantProvider.h>
#include <imtdb/IDatabaseEngine.h>


namespace imtauthdb
{


/**
	The permissions the contracts give to the groups of a user, selected in the database: the permissions and the time of
	every allocation are kept with it in the table of the allocations (CContractDbDelegateComp), the groups the grantee
	chose in the table of the received groups (CContractPartyPrivateDbDelegateComp). One query reads them for all the
	contracts and gives each set of permissions once.
*/
class CContractGrantProviderComp:
			public ilog::CLoggerComponentBase,
			virtual public imtauth::IContractGrantProvider
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CContractGrantProviderComp);
		I_REGISTER_INTERFACE(imtauth::IContractGrantProvider);
		I_ASSIGN(m_databaseEngineCompPtr, "DatabaseEngine", "Database of the contracts and the records of their parties", true, "DatabaseEngine");
		I_ASSIGN(m_contractsTableNameAttrPtr, "ContractsTableName", "Table of the contracts", true, "TenantContracts");
		I_ASSIGN(m_allocationsTableNameAttrPtr, "AllocationsTableName", "Table of the permissions the contracts give", true, "TenantContractAllocations");
		I_ASSIGN(m_receivedGroupsTableNameAttrPtr, "ReceivedGroupsTableName", "Table of the groups the parties chose to receive the permissions", true, "TenantContractReceivedGroups");
	I_END_COMPONENT;

	// reimplemented (imtauth::IContractGrantProvider)
	virtual bool GetGrantsInForce(
				const QByteArrayList& granteeTenantIds,
				const QByteArrayList& groupIds,
				const QByteArray& grantorTenantId,
				const QByteArray& productId,
				imtauth::ContractGrants& grants) const override;

private:
	I_REF(imtdb::IDatabaseEngine, m_databaseEngineCompPtr);
	I_ATTR(QByteArray, m_contractsTableNameAttrPtr);
	I_ATTR(QByteArray, m_allocationsTableNameAttrPtr);
	I_ATTR(QByteArray, m_receivedGroupsTableNameAttrPtr);
};


} // namespace imtauthdb


