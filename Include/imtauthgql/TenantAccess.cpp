// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/TenantAccess.h>

// STL includes
#include <functional>

// Qt includes
#include <QtCore/QSet>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iprm/CIdParam.h>
#include <iprm/CParamsSet.h>
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtauth/imtauth.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/ITenantMembership.h>
#include <imtauth/TenantEvents.h>
#include <imtgql/IGqlContext.h>


namespace imtauthgql
{


namespace
{


bool CheckTenantRemovalWith(
			const QByteArrayList& tenantIds,
			const std::function<QByteArrayList(const QByteArray&, bool&)>& getChildTenantIds,
			const std::function<QString(const QByteArray&)>& getTenantName,
			QString& errorMessage)
{
	const QSet<QByteArray> removedTenantIds(tenantIds.cbegin(), tenantIds.cend());
	for (const QByteArray& tenantId : tenantIds){
		// Removing an organization whose sub-organizations could not be read would leave them orphaned
		bool isRead = false;
		const QByteArrayList childTenantIds = getChildTenantIds(tenantId, isRead);
		if (!isRead){
			errorMessage = QStringLiteral("The sub-organizations of \"%1\" could not be read. Try again.").arg(getTenantName(tenantId));
			return false;
		}

		int remainingChildCount = 0;
		for (const QByteArray& childTenantId : childTenantIds){
			if (!removedTenantIds.contains(childTenantId)){
				++remainingChildCount;
			}
		}

		if (remainingChildCount > 0){
			const QString tenantName = getTenantName(tenantId);
			errorMessage = remainingChildCount == 1
						? QStringLiteral("Organization \"%1\" has 1 sub-organization. Remove it first.").arg(tenantName)
						: QStringLiteral("Organization \"%1\" has %2 sub-organizations. Remove them first.").arg(tenantName, QString::number(remainingChildCount));
			return false;
		}
	}

	return true;
}


} // anonymous namespace


QByteArrayList GetEditOrganizationPermissions()
{
	return {s_changeOrganizationNamePermission, s_changeOrganizationDescriptionPermission};
}


QByteArrayList GetEditOrganizationMemberPermissions()
{
	return {s_inviteOrganizationMemberPermission, s_excludeOrganizationMemberPermission, s_changeOrganizationMemberRolePermission};
}


bool HasAnyOrganizationPermission(const QByteArrayList& heldPermissions, const QByteArrayList& requestedPermissions)
{
	for (const QByteArray& requestedPermission : requestedPermissions){
		if (imtauth::HasPermission(heldPermissions, requestedPermission)){
			return true;
		}
	}

	return false;
}


bool TenantUserAccess::IsOwnerOrCreator() const
{
	return isOwner || isCreator;
}


bool TenantUserAccess::WorksInTenant() const
{
	return IsOwnerOrCreator() || isMember;
}


bool TenantUserAccess::Holds(const QByteArrayList& requestedPermissions) const
{
	return IsOwnerOrCreator() || (isMember && HasAnyOrganizationPermission(permissions, requestedPermissions));
}


TenantUserAccess ReadTenantUserAccess(
			const imtauth::ITenantManager& tenantManager,
			const imtauth::ITenantMembershipManager* membershipManagerPtr,
			const QByteArray& userId,
			const QByteArray& tenantId)
{
	TenantUserAccess access;

	imtauth::ITenantInfoUniquePtr tenantPtr = tenantManager.GetTenant(tenantId);
	if (tenantPtr.IsValid()){
		access.isTenantRead = true;
		access.ownerId = tenantPtr->GetOwnerId();
		access.isOwner = !userId.isEmpty() && access.ownerId == userId;
		access.isCreator = !userId.isEmpty() && tenantPtr->GetCreatorId() == userId;
	}

	if (userId.isEmpty() || access.IsOwnerOrCreator() || membershipManagerPtr == nullptr){
		return access;
	}

	imtauth::ITenantMembershipUniquePtr membershipPtr = membershipManagerPtr->FindMembership(userId, tenantId);
	if (membershipPtr.IsValid()){
		access.hasMembership = true;
		access.isMember = membershipPtr->IsActive();
		if (access.isMember){
			access.permissions = membershipPtr->GetOrganizationPermissions();
		}
	}

	return access;
}


QSet<QByteArray> FilterUsersHolding(
			const imtauth::ITenantManager& tenantManager,
			const imtauth::ITenantMembershipManager* membershipManagerPtr,
			const QByteArrayList& userIds,
			const QByteArray& tenantId,
			const QByteArrayList& requestedPermissions)
{
	QSet<QByteArray> retVal;
	const imtauth::ITenantInfoUniquePtr tenantPtr = tenantManager.GetTenant(tenantId);
	for (const QByteArray& userId : userIds){
		if (tenantPtr.IsValid() && !userId.isEmpty() && (userId == tenantPtr->GetOwnerId() || userId == tenantPtr->GetCreatorId())){
			retVal.insert(userId);
		}
	}

	std::vector<imtauth::ITenantMembershipUniquePtr> memberships;
	if (membershipManagerPtr != nullptr){
		membershipManagerPtr->FindMemberships(userIds, tenantId, memberships);
	}

	for (const imtauth::ITenantMembershipUniquePtr& membershipPtr : memberships){
		if (membershipPtr->IsActive() && HasAnyOrganizationPermission(membershipPtr->GetOrganizationPermissions(), requestedPermissions)){
			retVal.insert(membershipPtr->GetUserId());
		}
	}

	return retVal;
}


void NotifyTenantChanged(istd::IChangeable& model, const QByteArray& tenantId)
{
	istd::IChangeable::ChangeSet changeSet(istd::IChangeable::CF_ANY);
	if (!tenantId.isEmpty()){
		changeSet += imtbase::IObjectCollection::CF_OBJECT_DATA_CHANGED;
		changeSet.SetChangeInfo(imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED, tenantId);
	}

	istd::CChangeNotifier changeNotifier(&model, &changeSet);
}


bool HasTenantIsolationAccess(
			const imtauth::ITenantManager& tenantManager,
			const imtauth::ITenantMembershipManager* membershipManagerPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			QString& errorMessage)
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr == nullptr){
		errorMessage = QStringLiteral("Access denied: request context is missing");
		return false;
	}

	const imtauth::IUserInfo* userInfoPtr = contextPtr->GetUserInfo();
	if (userInfoPtr != nullptr){
		if (userInfoPtr->IsAdmin()){
			return true;
		}
	}

	const QByteArray contextTenantId = contextPtr->GetTenantId();
	if (!contextTenantId.isEmpty()){
		if (contextTenantId == tenantId){
			return true;
		}

		errorMessage = QStringLiteral("Access denied: requested tenant does not match current tenant context");
		return false;
	}

	const QByteArray userId = contextPtr->GetUserId();
	if (userId.isEmpty()){
		errorMessage = QStringLiteral("Access denied: unauthenticated request context");
		return false;
	}

	if (ReadTenantUserAccess(tenantManager, membershipManagerPtr, userId, tenantId).WorksInTenant()){
		return true;
	}

	errorMessage = QStringLiteral("Access denied: tenant is outside current user scope");
	return false;
}


bool HasTenantManageAccess(
			const imtauth::ITenantManager& tenantManager,
			const imtauth::ITenantMembershipManager* membershipManagerPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArrayList& requiredOrgPermissions,
			QString& errorMessage)
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr == nullptr){
		errorMessage = QStringLiteral("Access denied: request context is missing");
		return false;
	}

	const imtauth::IUserInfo* userInfoPtr = contextPtr->GetUserInfo();
	if (userInfoPtr != nullptr && userInfoPtr->IsAdmin()){
		return true;
	}

	const QByteArray contextTenantId = contextPtr->GetTenantId();
	if (!contextTenantId.isEmpty() && contextTenantId != tenantId){
		errorMessage = QStringLiteral("Access denied: requested tenant does not match current tenant context");
		return false;
	}

	const QByteArray userId = contextPtr->GetUserId();
	if (userId.isEmpty()){
		errorMessage = QStringLiteral("Access denied: unauthenticated request context");
		return false;
	}

	// Without a permission that opens the command only the owner and the creator pass: the membership is not read
	const TenantUserAccess access = ReadTenantUserAccess(tenantManager, requiredOrgPermissions.isEmpty() ? nullptr : membershipManagerPtr, userId, tenantId);
	if (!access.isTenantRead){
		errorMessage = QStringLiteral("Organization not found");
		return false;
	}

	if (access.Holds(requiredOrgPermissions)){
		return true;
	}

	errorMessage = QStringLiteral("Access denied: insufficient permissions to manage tenant");
	return false;
}


bool CanCreateOrganization(const imtgql::IGqlContext& context)
{
	const imtauth::IUserInfo* userInfoPtr = context.GetUserInfo();
	if (userInfoPtr == nullptr){
		return false;
	}

	if (userInfoPtr->IsAdmin()){
		return true;
	}

	const QByteArray productId = context.GetProductId();
	const imtauth::IUserInfo::FeatureIds userPermissions = productId.isEmpty() ? userInfoPtr->GetPermissions() : userInfoPtr->GetPermissions(productId);

	if (!imtauth::HasPermission(userPermissions, imtauth::s_addOrganizationPermission, false)){
		return false;
	}

	return context.GetTenantId().isEmpty() || imtauth::HasPermission(context.GetTenantPermissions(), imtauth::s_addOrganizationPermission, false);
}


bool CheckTenantPermissionsChange(
			const imtauth::ITenantManager& tenantManager,
			const QByteArray& creatorId,
			const QByteArray& ownerId,
			const QByteArray& parentTenantId,
			const QByteArray& creatorTenantId,
			const QByteArrayList& currentPermissions,
			const QByteArrayList& newPermissions,
			const QByteArray& contextUserId,
			bool isSuperuser,
			QString& errorMessage)
{
	if (QSet<QByteArray>(newPermissions.begin(), newPermissions.end()) == QSet<QByteArray>(currentPermissions.begin(), currentPermissions.end())){
		return true;
	}

	if (!imtauth::IsTenantPermissionScopeEditor(creatorId, ownerId, parentTenantId, creatorTenantId, contextUserId, isSuperuser)){
		errorMessage = QStringLiteral("Only the creator of the organization, the owner of a sub-organization or the superuser can change its permissions");
		return false;
	}

	if (!parentTenantId.isEmpty()){
		const QByteArrayList parentPermissions = tenantManager.GetTenantPermissions(parentTenantId);
		for (const QByteArray& permission : newPermissions){
			if (!imtauth::HasPermission(parentPermissions, permission, false)){
				errorMessage = QStringLiteral("Permission '%1' is not available to the parent organization").arg(QString::fromUtf8(permission));
				return false;
			}
		}
	}

	return creatorTenantId.isEmpty() || CheckPartnerTenantPermissions(tenantManager, creatorTenantId, newPermissions, errorMessage);
}


bool CheckPartnerTenantPermissions(
			const imtauth::ITenantManager& tenantManager,
			const QByteArray& creatorTenantId,
			const QByteArrayList& permissions,
			QString& errorMessage)
{
	bool isRead = false;
	const imtauth::ITenantInfoUniquePtr creatorTenantPtr = tenantManager.GetTenant(creatorTenantId, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The organization that set this one up could not be read. Try again.");
		return false;
	}

	if (!creatorTenantPtr.IsValid()){
		errorMessage = QStringLiteral("The organization that set this one up no longer exists");
		return false;
	}

	const QByteArrayList creatorPermissions = creatorTenantPtr->GetTenantPermissions();
	for (const QByteArray& permission : permissions){
		if (!imtauth::HasPermission(creatorPermissions, permission, false)){
			errorMessage = QStringLiteral("Permission '%1' is not available to the organization that set this one up").arg(permission);
			return false;
		}
	}

	return true;
}


bool CheckTenantOwnerChange(
			const imtauth::ITenantMembershipManager& membershipManager,
			const imtauth::ITenantInfo& tenant,
			const QByteArray& newOwnerId,
			const QByteArray& contextUserId,
			bool isSuperuser,
			QString& errorMessage)
{
	if (!isSuperuser && (contextUserId.isEmpty() || tenant.GetOwnerId() != contextUserId)){
		errorMessage = QStringLiteral("Only the current owner can transfer ownership");
		return false;
	}

	if (!membershipManager.IsMember(newOwnerId, tenant.GetTenantId())){
		errorMessage = QStringLiteral("New owner must be a member of the tenant");
		return false;
	}

	return true;
}


bool NarrowSubOrganizationPermissions(imtauth::ITenantManager& tenantManager, const QByteArray& tenantId, QString& errorMessage)
{
	imtauth::ITenantInfoUniquePtr tenantPtr = tenantManager.GetTenant(tenantId);
	if (!tenantPtr.IsValid() || !tenantManager.SetTenantPermissions(tenantId, tenantPtr->GetTenantPermissions())){
		errorMessage = QStringLiteral("The organization was saved, but the permissions of its sub-organizations could not be narrowed. Save the organization again to retry.");
		return false;
	}

	return true;
}


bool CheckTenantRemovalAccess(const imtgql::IGqlContext* gqlContextPtr, const imtauth::ITenantInfo* tenantPtr, QString& errorMessage)
{
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if (userInfoPtr != nullptr && userInfoPtr->IsAdmin()){
		return true;
	}

	if (userInfoPtr != nullptr && tenantPtr != nullptr
				&& (tenantPtr->GetCreatorId() == gqlContextPtr->GetUserId() || tenantPtr->GetOwnerId() == gqlContextPtr->GetUserId())){
		return true;
	}

	errorMessage = QStringLiteral("An organization is removed only by its creator or its owner");

	return false;
}


bool CheckTenantRemoval(const imtauth::ITenantManager& tenantManager, const QByteArrayList& tenantIds, QString& errorMessage)
{
	return CheckTenantRemovalWith(
				tenantIds,
				[&tenantManager](const QByteArray& tenantId, bool& isRead){
					return tenantManager.GetChildTenantIds(tenantId, &isRead);
				},
				[&tenantManager](const QByteArray& tenantId){
					imtauth::ITenantInfoUniquePtr tenantPtr = tenantManager.GetTenant(tenantId);
					return tenantPtr.IsValid() ? tenantPtr->GetTenantName() : QString::fromUtf8(tenantId);
				},
				errorMessage);
}


bool CheckTenantRemoval(const imtbase::IObjectCollection& tenantCollection, const QByteArrayList& tenantIds, QString& errorMessage)
{
	auto getTenantInfo = [&tenantCollection](const QByteArray& tenantId, imtbase::IObjectCollection::DataPtr& dataPtr){
		return tenantCollection.GetObjectData(tenantId, dataPtr) ? dynamic_cast<const imtauth::ITenantInfo*>(dataPtr.GetPtr()) : nullptr;
	};

	return CheckTenantRemovalWith(
				tenantIds,
				[&tenantCollection, &getTenantInfo](const QByteArray& tenantId, bool& isRead){
					iprm::CIdParam parentTenantParam;
					parentTenantParam.SetId(tenantId);

					iprm::CParamsSet filterParams;
					filterParams.SetEditableParameter("ParentTenantId", &parentTenantParam);

					// A collection that does not know the filter returns every organization
					ilog::CMessageContainer readErrors;
					isRead = true;
					QByteArrayList childTenantIds;
					for (const QByteArray& candidateId : tenantCollection.GetElementIds(0, -1, &filterParams, &readErrors)){
						imtbase::IObjectCollection::DataPtr dataPtr;
						const imtauth::ITenantInfo* candidatePtr = getTenantInfo(candidateId, dataPtr);
						if (candidatePtr == nullptr){
							isRead = false;
						}
						else if (candidatePtr->GetParentTenantId() == tenantId){
							childTenantIds.append(candidateId);
						}
					}

					isRead = isRead && readErrors.GetWorstCategory() < istd::IInformationProvider::IC_ERROR;

					return childTenantIds;
				},
				[&getTenantInfo](const QByteArray& tenantId){
					imtbase::IObjectCollection::DataPtr dataPtr;
					const imtauth::ITenantInfo* tenantPtr = getTenantInfo(tenantId, dataPtr);
					return tenantPtr != nullptr ? tenantPtr->GetTenantName() : QString::fromUtf8(tenantId);
				},
				errorMessage);
}

QList<QVariantMap> CollectMembershipRemovals(const imtauth::ITenantMembershipManager& membershipManager, const QByteArray& tenantId, const QString& tenantName)
{
	namespace te = imtauth::TenantEvent;

	QList<QVariantMap> retVal;
	for (const QByteArray& membershipId : membershipManager.GetMembershipsByTenant(tenantId)){
		const imtauth::ITenantMembershipUniquePtr membershipPtr = membershipManager.GetMembership(membershipId);
		if (!membershipPtr.IsValid() || membershipPtr->GetUserId().isEmpty()){
			continue;
		}

		retVal.append({
					{te::s_type, te::s_membershipRemoved},
					{te::s_membershipId, membershipId},
					{te::s_userId, membershipPtr->GetUserId()},
					{te::s_tenantId, tenantId},
					{te::s_tenantName, tenantName}});
	}

	return retVal;
}


void PublishMembershipRemovals(imtauth::ITenantMembershipManager& membershipManager, const QList<QVariantMap>& removals)
{
	if (removals.isEmpty()){
		return;
	}

	// One notification of the manager for all members
	istd::CChangeNotifier changeNotifier(&membershipManager);

	for (const QVariantMap& removal : removals){
		imtauth::TenantEvent::Publish(&membershipManager, removal);
	}
}


} // namespace imtauthgql

