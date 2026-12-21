// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/CContractManagerOrganizationRolesComp.h>
#include <imtauth/IContractAudience.h>
#include <imtauth/IContractGroupMembers.h>
#include <imtauth/IContractJournal.h>
#include <imtauth/IContractMemberAcceptance.h>
#include <imtauth/IUserContractProvider.h>
#include <imtauth/IUserTenantConnections.h>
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
		I_ASSIGN(m_contractAudienceCompPtr, "ContractAudience", "The users the contracts with people address; without it a contract has no list of users", false, "ContractAudience");
		I_ASSIGN(m_userContractProviderCompPtr, "UserContractProvider", "The contracts of a user from every organization, read in the database; without it a user cannot list them", false, "UserContractProvider");
		I_ASSIGN(m_groupMembersCompPtr, "ContractGroupMembers", "The users of the groups of the internal contracts read in the database; without it each user of the groups is read alone", false, "ContractGroupMembers");
		I_ASSIGN(m_journalCompPtr, "ContractJournal", "The journals of the contracts read a page at a time in the database; without it a journal is read whole", false, "ContractJournal");
		I_ASSIGN(m_userConnectionsCompPtr, "UserConnections", "Connections of the users to the organizations: a user of a list who accepts the contract from outside is connected to its organization", false, "UserConnections");
	I_END_COMPONENT;

protected:
	I_REF(imtbase::IObjectCollection, m_acceptanceCollectionCompPtr);
	I_FACT(IContractMemberAcceptance, m_acceptanceFactoryCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_groupCollectionCompPtr);
	I_REF(IContractAudience, m_contractAudienceCompPtr);
	I_REF(IUserContractProvider, m_userContractProviderCompPtr);
	I_REF(IUserTenantConnections, m_userConnectionsCompPtr);
	I_REF(IContractGroupMembers, m_groupMembersCompPtr);
	I_REF(IContractJournal, m_journalCompPtr);
};


} // namespace imtauth
