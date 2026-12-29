// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IContractInfo.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the contracts: the contract with its state for the lists, and the indexes of its parties and of the
	permissions it gives.
	The index of the parties holds the organizations and the groups of the contracts.
	The parameter "PartyTenantId" selects the contracts of a party, "GranteeTenantIds" (IDs separated by commas) the
	contracts that give permissions to one of the grantees, and "GrantorTenantId" narrows those to one grantor;
	"AudienceTenantId" the concluded contracts of the organization with a list of users. "OfferingOnly" = "1" selects the
	contracts that offer their terms to users, "OfferingUserIds" (IDs separated by commas) those that can concern the users.
	The state is saved with its schedule: the lists read the state at their time, see imtauthdb::ContractStateAt.
*/
class CContractDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CContractDbDelegateComp)
		I_ASSIGN(m_dataFactoryCompPtr, "ContractFactory", "Factory of the stored objects", true, "ContractInfo");
		I_ASSIGN(m_partiesTableNameAttrPtr, "PartiesTableName", "Table of the parties of the contracts", true, "TenantContractParties");
		I_ASSIGN(m_allocationsTableNameAttrPtr, "AllocationsTableName", "Table of the permissions the contracts give", true, "TenantContractAllocations");
		I_ASSIGN(m_audienceTableNameAttrPtr, "AudienceTableName", "Table of the users the contracts with people address (CContractAudienceComp)", true, "ContractAudience");
	I_END_COMPONENT

protected:
	// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;
	virtual QString CreateDependentStatements(const QByteArray& objectId, const istd::IChangeable* objectPtr) const override;
	virtual bool CreateCustomFilterConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const override;

	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool CreateTableIfNeeded() override;

private:
	/**
		The contracts a list shows: "ListTenantId" with "ListOrganization" = "1" the contracts of the organization,
		with "ListGroupIds" also its concluded internal contracts binding one of the groups, "ListText" searches the
		number and the name, "ListSentOnly" = "1" leaves out the drafts never sent and "ListExcludedId" one contract,
		"ListPartyId" keeps the contracts with that party. "ListAudienceUserId" adds the concluded contracts of the
		organization that address the user.
	*/
	bool CreateListConditions(const iprm::IParamsSet& filterParams, QStringList& conditions) const;
	QString CreateAllocationRows(const QByteArray& objectId, const imtauth::IContractInfo& contract) const;

	/**
		In a database made before the index of the permissions: creates it and indexes the stored contracts again,
		their permissions and their parties with the groups, in one transaction.
	*/
	bool EnsureIndexes();

	/**
		The table of the users the contracts address, which the lists of the contracts read: made with the contracts.
	*/
	bool EnsureAudienceTable();

	/**
		The state of the contract and its schedule, which the lists read to know the state at their time, and whether it
		needs the acceptance of its users.
	*/
	Columns GetStateColumns(const imtauth::IContractInfo& contract) const;
	QPair<QString, QString> GetFrameworkColumn(const imtauth::IContractInfo* contractPtr) const;

	/**
		In a database made before the schedule of the states: adds its columns and fills them for the stored contracts.
	*/
	bool EnsureStateColumns();

	I_FACT(imtauth::IContractInfo, m_dataFactoryCompPtr);
	I_ATTR(QByteArray, m_partiesTableNameAttrPtr);
	I_ATTR(QByteArray, m_allocationsTableNameAttrPtr);
	I_ATTR(QByteArray, m_audienceTableNameAttrPtr);
};


} // namespace imtauthdb

