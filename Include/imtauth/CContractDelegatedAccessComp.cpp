// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CContractDelegatedAccessComp.h>


// Qt includes
#include <QtCore/QHash>

// ImtCore includes
#include <imtauth/imtauth.h>


namespace imtauth
{


// reimplemented (imtauth::IDelegatedAccess)

QByteArrayList CContractDelegatedAccessComp::GetDelegatedPermissions(
			const QByteArray& userId,
			const QByteArray& targetTenantId,
			const QByteArray& productId,
			bool* isReadPtr) const
{
	QByteArrayList retVal;
	if (targetTenantId.isEmpty()){
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return retVal;
	}

	QByteArrayList homeTenantIds;
	QSet<QByteArray> groupIds;
	bool isRead = !productId.isEmpty() && ReadUserScope(userId, homeTenantIds, groupIds);
	isRead = VisitUserAllocations(homeTenantIds, groupIds, targetTenantId, productId, [&](const IContractInfo::Allocation& allocation){
		for (const QByteArray& permissionId : allocation.permissionIds){
			if (!retVal.contains(permissionId)){
				retVal.append(permissionId);
			}
		}
	}) && isRead;

	if (homeTenantIds.contains(targetTenantId)){
		isRead = CollectMemberPermissions(userId, targetTenantId, productId, groupIds, retVal) && isRead;
	}

	isRead = VisitAudiencePermissions(userId, targetTenantId, productId, [&retVal](const QByteArray& /*tenantId*/, const QByteArrayList& permissionIds){
		for (const QByteArray& permissionId : permissionIds){
			if (!retVal.contains(permissionId)){
				retVal.append(permissionId);
			}
		}
	}) && isRead;

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


QByteArrayList CContractDelegatedAccessComp::GetDelegatingTenantIds(const QByteArray& userId, const QByteArray& productId, bool* isReadPtr) const
{
	QByteArrayList retVal;
	QByteArrayList homeTenantIds;
	QSet<QByteArray> groupIds;
	const bool isScopeRead = !productId.isEmpty() && ReadUserScope(userId, homeTenantIds, groupIds);
	bool isRead = VisitUserAllocations(homeTenantIds, groupIds, QByteArray(), productId, [&](const IContractInfo::Allocation& allocation){
		if (!retVal.contains(allocation.grantorTenantId)){
			retVal.append(allocation.grantorTenantId);
		}
	});

	// The organizations whose contracts address the user: it works in them without being a member
	isRead = VisitAudiencePermissions(userId, QByteArray(), productId, [&retVal, &homeTenantIds](const QByteArray& tenantId, const QByteArrayList& /*permissionIds*/){
		if (!homeTenantIds.contains(tenantId) && !retVal.contains(tenantId)){
			retVal.append(tenantId);
		}
	}) && isRead;

	if (isReadPtr != nullptr){
		*isReadPtr = isRead && isScopeRead;
	}

	return retVal;
}


bool CContractDelegatedAccessComp::HasDelegatedAccess(const QByteArray& userId, const QByteArray& targetTenantId, const QByteArray& productId, bool* isReadPtr) const
{
	bool hasAccess = false;
	QByteArrayList homeTenantIds;
	QSet<QByteArray> groupIds;
	bool isRead = !targetTenantId.isEmpty() && !productId.isEmpty()
				&& ReadUserScope(userId, homeTenantIds, groupIds)
				&& VisitUserAllocations(homeTenantIds, groupIds, targetTenantId, productId, [&hasAccess](const IContractInfo::Allocation& /*allocation*/){
					hasAccess = true;
				});

	if (!hasAccess && !targetTenantId.isEmpty() && !productId.isEmpty()){
		isRead = VisitAudiencePermissions(userId, targetTenantId, productId, [&hasAccess](const QByteArray& /*tenantId*/, const QByteArrayList& /*permissionIds*/){
			hasAccess = true;
		}) && isRead;
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return hasAccess;
}


// private methods

bool CContractDelegatedAccessComp::VisitAudiencePermissions(
			const QByteArray& userId,
			const QByteArray& tenantId,
			const QByteArray& productId,
			const AudienceVisitor& visitor) const
{
	if (!m_contractAudienceCompPtr.IsValid() || userId.isEmpty() || productId.isEmpty()){
		return true;
	}

	// Only the contracts addressing the user, found by the index of its ID: not every contract of an organization
	UserAudienceEntries entries;
	if (!m_contractAudienceCompPtr->GetUserAudiences(userId, entries)){
		return false;
	}

	bool isRead = true;
	const QDateTime now = QDateTime::currentDateTimeUtc();
	QHash<QByteArray, QSet<QByteArray>> scopes;
	for (const UserAudienceEntry& entry : std::as_const(entries)){
		IContractInfoUniquePtr contractPtr = m_contractProviderCompPtr->GetContract(entry.contractId);
		if (!contractPtr.IsValid()){
			isRead = false;

			continue;
		}

		const QByteArray initiatorTenantId = contractPtr->GetInitiatorTenantId();
		if (contractPtr->GetProductId() != productId || (!tenantId.isEmpty() && initiatorTenantId != tenantId) || !IsContractInForce(*contractPtr, now)){
			continue;
		}

		ContractMemberAnswer answer = CMA_PENDING;
		if (!ReadMemberAnswer(*m_contractProviderCompPtr, entry.contractId, userId, answer)){
			isRead = false;

			continue;
		}

		const bool isAcceptanceRequired = entry.acceptanceRequired < 0 ? contractPtr->IsPersonalAcceptanceRequired() : entry.acceptanceRequired > 0;
		const QByteArrayList contractPermissionIds = GetAudiencePermissions(*contractPtr, isAcceptanceRequired, answer, now);
		if (contractPermissionIds.isEmpty()){
			continue;
		}

		// The organization gives no more than it holds now
		auto scopeIter = scopes.constFind(initiatorTenantId);
		if (scopeIter == scopes.constEnd()){
			const QByteArrayList scope = m_tenantManagerCompPtr->GetTenantPermissions(initiatorTenantId);
			scopeIter = scopes.insert(initiatorTenantId, QSet<QByteArray>(scope.begin(), scope.end()));
		}

		QByteArrayList permissionIds;
		for (const QByteArray& permissionId : contractPermissionIds){
			if (scopeIter->contains(permissionId)){
				permissionIds.append(permissionId);
			}
		}

		if (!permissionIds.isEmpty()){
			visitor(initiatorTenantId, permissionIds);
		}
	}

	return isRead;
}


bool CContractDelegatedAccessComp::ReadUserScope(const QByteArray& userId, QByteArrayList& homeTenantIds, QSet<QByteArray>& groupIds) const
{
	if (userId.isEmpty()){
		return false;
	}

	bool isRead = true;
	for (const QByteArray& membershipId : m_membershipManagerCompPtr->GetMembershipsByUser(userId, &isRead)){
		ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
		if (!membershipPtr.IsValid()){
			isRead = false;

			continue;
		}

		if (membershipPtr->IsActive() && !membershipPtr->GetTenantId().isEmpty()){
			homeTenantIds.append(membershipPtr->GetTenantId());
		}
	}

	return ReadUserGroupIds(*m_userCollectionCompPtr, *m_groupCollectionCompPtr, userId, groupIds) && isRead;
}


bool CContractDelegatedAccessComp::VisitUserAllocations(
			const QByteArrayList& homeTenantIds,
			const QSet<QByteArray>& groupIds,
			const QByteArray& grantorTenantId,
			const QByteArray& productId,
			const AllocationVisitor& visitor) const
{
	if (productId.isEmpty()){
		return false;
	}

	bool isRead = true;
	if (groupIds.isEmpty()){
		return isRead;
	}

	QHash<QByteArray, QSet<QByteArray>> grantorScopes;
	auto visitBounded = [&](const IContractInfo::Allocation& allocation){
		// A grantor gives no more than it holds now, whatever it held when the contract was concluded
		auto scopeIter = grantorScopes.constFind(allocation.grantorTenantId);
		if (scopeIter == grantorScopes.constEnd()){
			const QByteArrayList scope = m_tenantManagerCompPtr->GetTenantPermissions(allocation.grantorTenantId);
			scopeIter = grantorScopes.insert(allocation.grantorTenantId, QSet<QByteArray>(scope.begin(), scope.end()));
		}

		IContractInfo::Allocation boundedAllocation = allocation;
		boundedAllocation.permissionIds.clear();
		for (const QByteArray& permissionId : allocation.permissionIds){
			if (scopeIter->contains(permissionId)){
				boundedAllocation.permissionIds.append(permissionId);
			}
		}

		if (!boundedAllocation.permissionIds.isEmpty()){
			visitor(boundedAllocation);
		}
	};

	// The grants selected in the database: the cost does not follow the number of the contracts. The tables are made
	// with the collections, which are created when first used: until then the contracts are read
	ContractGrants grants;
	if (m_grantProviderCompPtr.IsValid()
				&& m_grantProviderCompPtr->GetGrantsInForce(homeTenantIds, QByteArrayList(groupIds.cbegin(), groupIds.cend()), grantorTenantId, productId, grants)){
		for (const ContractGrant& grant : std::as_const(grants)){
			IContractInfo::Allocation allocation;
			allocation.grantorTenantId = grant.grantorTenantId;
			allocation.granteeTenantId = grant.granteeTenantId;
			allocation.permissionIds = grant.permissionIds;
			visitBounded(allocation);
		}

		return true;
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const QByteArray& homeTenantId : std::as_const(homeTenantIds)){
		if (homeTenantId == grantorTenantId){
			continue;
		}

		// The groups the organization chose for all its contracts, read once and only when a contract follows them
		IContractPartyPrivateInfoUniquePtr organizationRecordPtr;
		bool isOrganizationRecordRead = false;

		// Only the contracts that give the organization something: not every contract it is a party of
		bool areContractsRead = false;
		const ContractInfoList contracts = m_contractProviderCompPtr->GetContractsGivingTo({homeTenantId}, grantorTenantId, productId, &areContractsRead);
		isRead = isRead && areContractsRead;

		for (const IContractInfoSharedPtr& contractPtr : contracts){
			if (!contractPtr.IsValid() || contractPtr->GetProductId() != productId){
				continue;
			}

			IContractPartyPrivateInfoUniquePtr privateInfoPtr;
			for (const IContractInfo::Allocation& allocation : contractPtr->GetAllocations()){
				if (allocation.granteeTenantId != homeTenantId || (!grantorTenantId.isEmpty() && allocation.grantorTenantId != grantorTenantId)){
					continue;
				}

				if (!IsAllocationInForce(*contractPtr, allocation, now)){
					continue;
				}

				// The party decides which of its groups get the permissions; no group is nobody
				if (!privateInfoPtr.IsValid()){
					privateInfoPtr = m_contractProviderCompPtr->GetPrivateInfo(contractPtr->GetContractId(), homeTenantId);
					if (!privateInfoPtr.IsValid()){
						isRead = false;

						break;
					}
				}

				QByteArrayList allocationGroupIds;
				if (!FindAllocationGroupIds(*privateInfoPtr, allocation.allocationId, allocationGroupIds) && !privateInfoPtr->IsReceivedGroupsChosen()
							&& !isOrganizationRecordRead){
					isOrganizationRecordRead = true;
					organizationRecordPtr = m_contractProviderCompPtr->GetPrivateInfo(GetOrganizationRecordId(productId), homeTenantId);
					isRead = isRead && organizationRecordPtr.IsValid();
				}

				bool isGroupOfUser = false;
				for (const QByteArray& groupId : GetReceivedGroupIds(*privateInfoPtr, organizationRecordPtr.GetPtr(), allocation.allocationId)){
					isGroupOfUser = isGroupOfUser || groupIds.contains(groupId);
				}

				if (isGroupOfUser){
					visitBounded(allocation);
				}
			}
		}
	}

	return isRead;
}


bool CContractDelegatedAccessComp::CollectMemberPermissions(
			const QByteArray& userId,
			const QByteArray& tenantId,
			const QByteArray& productId,
			const QSet<QByteArray>& groupIds,
			QByteArrayList& permissionIds) const
{
	if (groupIds.isEmpty() || productId.isEmpty()){
		return true;
	}

	// Only the contracts of the organization that give something to a group of the user
	bool isRead = true;
	const ContractInfoList contracts = m_contractProviderCompPtr->GetContractsGivingTo(QByteArrayList(groupIds.begin(), groupIds.end()), tenantId, productId, &isRead);
	const QDateTime now = QDateTime::currentDateTimeUtc();

	// The organization gives no more than it holds now
	QSet<QByteArray> tenantScope;
	bool isScopeRead = false;
	for (const IContractInfoSharedPtr& contractPtr : contracts){
		if (!contractPtr.IsValid() || contractPtr->GetProductId() != productId || contractPtr->GetInitiatorTenantId() != tenantId
					|| !IsInternalContract(*contractPtr) || !IsContractInForce(*contractPtr, now)){
			continue;
		}

		// Read the answers only for a contract that gives something to a group of the user
		bool isForUser = false;
		for (const IContractInfo::Allocation& allocation : contractPtr->GetAllocations()){
			isForUser = isForUser || groupIds.contains(allocation.granteeTenantId);
		}

		if (!isForUser){
			continue;
		}

		QByteArrayList contractPermissionIds;
		if (!ReadMemberPermissions(*m_contractProviderCompPtr, *contractPtr, userId, groupIds, now, contractPermissionIds)){
			isRead = false;

			continue;
		}

		if (contractPermissionIds.isEmpty()){
			continue;
		}

		if (!isScopeRead){
			const QByteArrayList scope = m_tenantManagerCompPtr->GetTenantPermissions(tenantId);
			tenantScope = QSet<QByteArray>(scope.begin(), scope.end());
			isScopeRead = true;
		}

		for (const QByteArray& permissionId : contractPermissionIds){
			if (tenantScope.contains(permissionId) && !permissionIds.contains(permissionId)){
				permissionIds.append(permissionId);
			}
		}
	}

	return isRead;
}


} // namespace imtauth


