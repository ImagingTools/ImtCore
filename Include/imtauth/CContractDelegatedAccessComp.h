// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QSet>

// STL includes
#include <functional>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtauth/ContractState.h>
#include <imtauth/IContractAudience.h>
#include <imtauth/IContractGrantProvider.h>
#include <imtauth/IContractProvider.h>
#include <imtauth/IDelegatedAccess.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	The delegated access of the users from the allocations in force of the contracts of their organizations,
	given to the groups the users are in, and from the contracts with people that address them: a user of such a list
	need not be a member of the organization that made the contract.
*/
class CContractDelegatedAccessComp:
			public icomp::CComponentBase,
			virtual public IDelegatedAccess
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CContractDelegatedAccessComp);
		I_REGISTER_INTERFACE(IDelegatedAccess);
		I_ASSIGN(m_contractProviderCompPtr, "ContractProvider", "Contracts of the organizations", true, "ContractProvider");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "The organizations of the users", true, "TenantMembershipManager");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Users: the groups they are in", true, "UserCollection");
		I_ASSIGN(m_groupCollectionCompPtr, "GroupCollection", "Groups: their parent groups", true, "UserGroupCollection");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations: the permissions a grantor holds now", true, "TenantManager");
		I_ASSIGN(m_grantProviderCompPtr, "GrantProvider", "The grants of the contracts selected in their database; without it every contract giving to the organizations is read", false, "GrantProvider");
		I_ASSIGN(m_contractAudienceCompPtr, "ContractAudience", "The users the contracts with people address; without it they give nothing to their lists", false, "ContractAudience");
	I_END_COMPONENT;

	// reimplemented (imtauth::IDelegatedAccess)
	virtual QByteArrayList GetDelegatedPermissions(
				const QByteArray& userId,
				const QByteArray& targetTenantId,
				const QByteArray& productId,
				bool* isReadPtr = nullptr) const override;
	virtual QByteArrayList GetDelegatingTenantIds(const QByteArray& userId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;
	virtual bool HasDelegatedAccess(const QByteArray& userId, const QByteArray& targetTenantId, const QByteArray& productId, bool* isReadPtr = nullptr) const override;

private:
	typedef std::function<void(const QByteArray& tenantId, const QByteArrayList& permissionIds)> AudienceVisitor;

	/**
		Visit what the contracts in force addressing the user give it, each within what its initiator holds now; a
		contract that gives the user nothing is not visited. The answer of the user is read for each contract: a user may
		refuse a contract that needed no acceptance.
		\param tenantId An empty one visits the contracts of every organization.
	*/
	bool VisitAudiencePermissions(const QByteArray& userId, const QByteArray& tenantId, const QByteArray& productId, const AudienceVisitor& visitor) const;

	/**
		The organizations the user is an active member of, and its groups with their parents.
	*/
	bool ReadUserScope(const QByteArray& userId, QByteArrayList& homeTenantIds, QSet<QByteArray>& groupIds) const;

	typedef std::function<void(const IContractInfo::Allocation& allocation)> AllocationVisitor;

	/**
		Visit the allocations in force given to one of the organizations of the user and to groups the user is in,
		each with the permissions its grantor holds now only; an allocation of none of them is not visited.
		With the grant provider an allocation is visited once for each grantor, grantee and set of permissions.
		\param grantorTenantId An empty one visits the allocations of every grantor.
	*/
	bool VisitUserAllocations(
				const QByteArrayList& homeTenantIds,
				const QSet<QByteArray>& groupIds,
				const QByteArray& grantorTenantId,
				const QByteArray& productId,
				const AllocationVisitor& visitor) const;

	/**
		Add what the internal contracts of the organization of the user give its groups the user is in,
		within the permissions the organization holds now.
	*/
	bool CollectMemberPermissions(
				const QByteArray& userId,
				const QByteArray& tenantId,
				const QByteArray& productId,
				const QSet<QByteArray>& groupIds,
				QByteArrayList& permissionIds) const;

private:
	I_REF(IContractProvider, m_contractProviderCompPtr);
	I_REF(ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_groupCollectionCompPtr);
	I_REF(ITenantManager, m_tenantManagerCompPtr);
	I_REF(IContractGrantProvider, m_grantProviderCompPtr);
	I_REF(IContractAudience, m_contractAudienceCompPtr);
};


} // namespace imtauth


