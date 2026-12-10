// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/CContractManagerOrganizationRolesComp.h>
#include <imtauth/IContractMemberAcceptance.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	The users of the groups of the internal contracts and their answers a contract manager reads and stores.
*/
class CContractManagerMembersComp: public CContractManagerOrganizationRolesComp
{
public:
	typedef CContractManagerOrganizationRolesComp BaseClass;

	I_BEGIN_BASE_COMPONENT(CContractManagerMembersComp);
		I_ASSIGN(m_acceptanceCollectionCompPtr, "AcceptanceCollection", "Answers of the users of the groups to the internal contracts", true, "ContractMemberAcceptanceCollection");
		I_ASSIGN(m_acceptanceFactoryCompPtr, "AcceptanceFactory", "Factory of an answer of a user", true, "ContractMemberAcceptance");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Users: the groups they are in", true, "UserCollection");
		I_ASSIGN(m_groupCollectionCompPtr, "GroupCollection", "Groups: their names and parent groups", true, "UserGroupCollection");
	I_END_COMPONENT;

protected:
	I_REF(imtbase::IObjectCollection, m_acceptanceCollectionCompPtr);
	I_FACT(IContractMemberAcceptance, m_acceptanceFactoryCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_groupCollectionCompPtr);
};


} // namespace imtauth


