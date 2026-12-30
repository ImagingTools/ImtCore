// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IContractPartyPrivateInfo.h>
#include <imtauthdb/CSerializedObjectDbDelegateCompBase.h>


namespace imtauthdb
{


/**
	SQL delegate of the records the parties of the contracts keep for themselves.
	The groups a party chose to receive the permissions of a contract are kept as rows of their own table: the rights of a
	user are found from them in the database, without reading every record (see imtauthdb::CContractGrantProviderComp).
	A row with the allocation ID holds a group chosen for that allocation, one with an empty allocation ID a group chosen
	for the whole contract; an empty group ID marks a choice of no group.
*/
class CContractPartyPrivateDbDelegateComp: public CSerializedObjectDbDelegateCompBase
{
public:
	typedef CSerializedObjectDbDelegateCompBase BaseClass;

	I_BEGIN_COMPONENT(CContractPartyPrivateDbDelegateComp)
		I_ASSIGN(m_dataFactoryCompPtr, "PrivateInfoFactory", "Factory of the stored objects", true, "ContractPartyPrivateInfo");
		I_ASSIGN(m_receivedGroupsTableNameAttrPtr, "ReceivedGroupsTableName", "Table of the groups the parties chose to receive the permissions", true, "TenantContractReceivedGroups");
	I_END_COMPONENT

protected:
	// reimplemented (imtauthdb::CSerializedObjectDbDelegateCompBase)
	virtual istd::IChangeableUniquePtr CreateDataObject() const override;
	virtual bool GetColumns(const istd::IChangeable& object, Columns& columns) const override;
	virtual QString CreateDependentStatements(const QByteArray& objectId, const istd::IChangeable* objectPtr) const override;

	// reimplemented (imtdb::CSqlDatabaseObjectDelegateCompBase)
	virtual bool CreateTableIfNeeded() override;

private:
	/**
		In a database made before the table of the received groups: creates it and fills it from the stored records, in one
		transaction.
	*/
	bool EnsureReceivedGroupsTable();

	I_FACT(imtauth::IContractPartyPrivateInfo, m_dataFactoryCompPtr);
	I_ATTR(QByteArray, m_receivedGroupsTableNameAttrPtr);
};


} // namespace imtauthdb


