// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CTenantManagerControllerComp.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/TenantAccess.h>
#include <imtauthgql/AuditLogAccess.h>
#include <imtauthgql/ReadObjectsById.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Tenants.h>


// Qt includes
#include <QtCore/QSet>
#include <QtCore/QMap>
#include <QtCore/QUuid>

// ImtCore includes
#include <imtauth/AuditLog.h>
#include <imtauth/CContractInfo.h>
#include <imtauth/ContractState.h>
#include <imtauth/imtauth.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/ITenantMembership.h>
#include <iqt/iqt.h>
#include <imtgql/IGqlContext.h>
#include <imtgql/imtgql.h>
#include <imtbase/imtbase.h>
#include <imtsdl/TElementList.h>


namespace
{


// The most rows of the address book one request gets
constexpr int s_maxAddressBookPageSize = 500;


QString NormalizeTenantName(const QString& tenantName)
{
	return tenantName.trimmed();
}


bool HasTenantNameConflict(
			const imtauth::ITenantManager& tenantManager,
			const QString& tenantName,
			const QByteArray& excludeTenantId)
{
	const QString normalizedName = NormalizeTenantName(tenantName);
	if (normalizedName.isEmpty()){
		return false;
	}

	for (const QByteArray& id : tenantManager.FindTenantIdsByName(normalizedName)){
		if (excludeTenantId.isEmpty() || id != excludeTenantId){
			return true;
		}
	}

	return false;
}


bool UserExists(const imtbase::IObjectCollection* userCollectionPtr, const QByteArray& userId)
{
	if (userCollectionPtr == nullptr || userId.isEmpty() || !imtbase::isValidUuid(userId)){
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	return userCollectionPtr->GetObjectData(userId, dataPtr) && dataPtr.GetPtr() != nullptr;
}


/// The active member of the request leaves the organization: the members it sends are without the member itself
bool IsLeavingTenant(
			const imtauth::ITenantMembershipManager& membershipManager,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QSet<QByteArray>& newUserIds)
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr == nullptr || (!contextPtr->GetTenantId().isEmpty() && contextPtr->GetTenantId() != tenantId)){
		return false;
	}

	const QByteArray userId = contextPtr->GetUserId();
	if (userId.isEmpty() || newUserIds.contains(userId)){
		return false;
	}

	const imtauth::ITenantMembershipUniquePtr membershipPtr = membershipManager.FindMembership(userId, tenantId);

	return membershipPtr.IsValid() && membershipPtr->IsActive();
}


} // anonymous namespace


namespace imtauthgql
{

// protected methods

// reimplemented (sdl::V1_0::imtauth::CTenantsGqlHandlerCompBase)

sdl::V1_0::imtauth::CGetTenantIdsPayload CTenantManagerControllerComp::OnGetTenantIds(
			const sdl::V1_0::imtauth::CGetTenantIdsGqlRequest& /*getTenantIdsRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetTenantIdsPayload response;

	if (!m_tenantManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'TenantManager' was not set", "CTenantManagerControllerComp");
		return response;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const QByteArray userId = contextPtr != nullptr ? contextPtr->GetUserId() : QByteArray();
	if (userId.isEmpty()){
		response.errorMessage = QStringLiteral("Access denied: unauthenticated request context");
		return response;
	}

	const imtauth::IUserInfo* userInfoPtr = contextPtr->GetUserInfo();
	const bool isAdmin = userInfoPtr != nullptr && userInfoPtr->IsAdmin();

	// Users other than administrators learn only the organizations they own, created, or belong to.
	QByteArrayList visibleTenantIds;
	if (!isAdmin){
		visibleTenantIds = m_tenantManagerCompPtr->GetOwnedOrCreatedTenantIds(userId);
		if (m_membershipManagerCompPtr.IsValid()){
			for (const QByteArray& membershipId : m_membershipManagerCompPtr->GetMembershipsByUser(userId)){
				imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
				if (membershipPtr.IsValid() && membershipPtr->IsActive() && !visibleTenantIds.contains(membershipPtr->GetTenantId())){
					visibleTenantIds.append(membershipPtr->GetTenantId());
				}
			}
		}
	}

	const QByteArrayList ids = isAdmin ? m_tenantManagerCompPtr->GetTenantIds() : visibleTenantIds;

	response.tenantIds.Emplace().FromList(ids);

	return response;
}


sdl::V1_0::imtauth::CGetTenantPayload CTenantManagerControllerComp::OnGetTenant(
			const sdl::V1_0::imtauth::CGetTenantGqlRequest& getTenantRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CGetTenantPayload response;

	if (!m_tenantManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'TenantManager' was not set", "CTenantManagerControllerComp");
		return response;
	}

	QByteArray tenantId;
	sdl::V1_0::imtauth::GetTenantRequestArguments arguments = getTenantRequest.GetRequestedArguments();
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		return response;
	}
	if (!imtbase::isValidUuid(tenantId)){
		response.errorMessage = QStringLiteral("Invalid tenant ID format");
		return response;
	}

	QString accessError;
	if (!HasTenantIsolationAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				accessError)){
		response.errorMessage = accessError;
		return response;
	}

	bool isRead = false;
	imtauth::ITenantInfoUniquePtr tenantInfoPtr = m_tenantManagerCompPtr->GetTenant(tenantId, &isRead);

	if (!tenantInfoPtr.IsValid()){
		// A failed read is an error of the request, so a caller does not take it for an absent organization
		if (!isRead){
			errorMessage = QStringLiteral("The organization could not be read.");
			return response;
		}
		response.errorMessage = QStringLiteral("Organization not found");
		return response;
	}

	sdl::V1_0::imtauth::CTenantData tenantData;
	tenantData.id = tenantInfoPtr->GetTenantId();
	tenantData.name = tenantInfoPtr->GetTenantName();
	tenantData.description = tenantInfoPtr->GetTenantDescription();
	tenantData.ownerId = tenantInfoPtr->GetOwnerId();
	tenantData.creatorId = tenantInfoPtr->GetCreatorId();
	tenantData.isActive = tenantInfoPtr->IsActive();
	tenantData.createdAt = tenantInfoPtr->GetCreatedAt();
	tenantData.updatedAt = tenantInfoPtr->GetUpdatedAt();
	tenantData.tenantPermissions.Emplace().FromList(tenantInfoPtr->GetTenantPermissions());
	tenantData.parentTenantId = tenantInfoPtr->GetParentTenantId();
	tenantData.creatorTenantId = tenantInfoPtr->GetCreatorTenantId();
	if (!tenantInfoPtr->GetCreatorTenantId().isEmpty()){
		const imtauth::ITenantInfoUniquePtr creatorTenantPtr = m_tenantManagerCompPtr->GetTenant(tenantInfoPtr->GetCreatorTenantId());
		if (creatorTenantPtr.IsValid()){
			tenantData.creatorTenantName = creatorTenantPtr->GetTenantName();
		}
	}

	tenantData.isSystemTenant = (tenantInfoPtr->GetTenantId() == imtauth::GetSystemTenantId());

	const imtgql::IGqlContext* ctx = gqlRequest.GetRequestContext();
	if (ctx != nullptr){
		tenantData.currentUserId = ctx->GetUserId();
	}

	// Populate the organization permissions available to the current user in this tenant
	if (m_membershipManagerCompPtr.IsValid() && tenantData.currentUserId.has_value()){
		QByteArray currentUid = *tenantData.currentUserId;
		imtauth::ITenantMembershipUniquePtr myMs = m_membershipManagerCompPtr->FindMembership(currentUid, tenantId);
		if (myMs.IsValid()){
			tenantData.currentUserOrganizationPermissions.Emplace().FromList(myMs->GetOrganizationPermissions());
		}
	}

	// Populate members (id + name) from TenantMemberships
	if (m_membershipManagerCompPtr.IsValid()){
		QByteArrayList membershipIds = m_membershipManagerCompPtr->GetMembershipsByTenant(tenantId);
		tenantData.members.Emplace();
		for (const QByteArray& msId : std::as_const(membershipIds)){
			imtauth::ITenantMembershipUniquePtr msPtr = m_membershipManagerCompPtr->GetMembership(msId);
			if (msPtr.IsValid() && msPtr->IsActive()){
				QByteArray userId = msPtr->GetUserId();
				sdl::V1_0::imtauth::CTenantMemberEntry memberEntry;
				memberEntry.id = userId;

				if (m_userCollectionCompPtr.IsValid()){
					memberEntry.name = imtauth::GetUserName(*m_userCollectionCompPtr, userId);
				}

				tenantData.members->push_back(memberEntry);
			}
		}
	}

	response.tenant = tenantData;

	return response;
}


sdl::V1_0::imtauth::CGetTenantPermissionsPayload CTenantManagerControllerComp::OnGetTenantPermissions(
			const sdl::V1_0::imtauth::CGetTenantPermissionsGqlRequest& getTenantPermissionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetTenantPermissionsPayload response;

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}

	QByteArray tenantId;
	sdl::V1_0::imtauth::GetTenantPermissionsRequestArguments arguments = getTenantPermissionsRequest.GetRequestedArguments();
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		return response;
	}
	if (!imtbase::isValidUuid(tenantId)){
		response.errorMessage = QStringLiteral("Invalid tenant ID format");
		return response;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				{s_viewOrganizationPermissionsPermission, s_viewOrganizationRolesPermission},
				accessError)){
		response.errorMessage = accessError;
		return response;
	}

	QByteArrayList tenantPermissions = m_tenantManagerCompPtr->GetTenantPermissions(tenantId);
	QSet<QByteArray> seenPermissionIds;
	QByteArrayList normalizedPermissionIds;
	for (const QByteArray& permId : tenantPermissions){
		QByteArray normalizedPermId = permId.trimmed();
		if (!normalizedPermId.isEmpty() && !seenPermissionIds.contains(normalizedPermId)){
			seenPermissionIds.insert(normalizedPermId);
			normalizedPermissionIds.append(normalizedPermId);
		}
	}

	response.permissionIds.Emplace().FromList(normalizedPermissionIds);

	return response;
}


sdl::V1_0::imtauth::CCreateTenantPayload CTenantManagerControllerComp::OnCreateTenant(
			const sdl::V1_0::imtauth::CCreateTenantGqlRequest& createTenantRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCreateTenantPayload response;

	if (!m_tenantManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'TenantManager' was not set", "CTenantManagerControllerComp");
		return response;
	}

	QString name;
	QString description;
	// An organization created from inside another one is its sub-organization; the parent is never chosen
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray parentTenantId = gqlContextPtr != nullptr ? gqlContextPtr->GetTenantId() : QByteArray();
	const QByteArray creatorId = gqlContextPtr != nullptr ? gqlContextPtr->GetUserId() : QByteArray();
	QByteArray ownerId = creatorId;

	if (gqlContextPtr == nullptr || !CanCreateOrganization(*gqlContextPtr)){
		response.errorMessage = QStringLiteral("Permission denied: /OrganizationManagement/Add");
		return response;
	}

	sdl::V1_0::imtauth::CreateTenantRequestArguments arguments = createTenantRequest.GetRequestedArguments();
	if (arguments.input->name){
		name = *arguments.input->name;
	}
	if (arguments.input->description){
		description = *arguments.input->description;
	}
	if (arguments.input->ownerId){
		ownerId = *arguments.input->ownerId;
	}
	if (arguments.input->parentTenantId && !arguments.input->parentTenantId->isEmpty() && *arguments.input->parentTenantId != parentTenantId){
		response.errorMessage = QStringLiteral("The parent of a new organization is the organization you work in");
		return response;
	}

	name = NormalizeTenantName(name);
	if (name.isEmpty()){
		response.errorMessage = QStringLiteral("Organization name is required");
		return response;
	}

	if (!m_userCollectionCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("User collection is not configured");
		return response;
	}

	if (!UserExists(m_userCollectionCompPtr.GetPtr(), ownerId)){
		response.errorMessage = QStringLiteral("Owner user not found");
		return response;
	}

	if (HasTenantNameConflict(*m_tenantManagerCompPtr.GetPtr(), name, QByteArray())){
		response.errorMessage = QStringLiteral("An organization with this name already exists");
		return response;
	}

	QByteArray tenantId = m_tenantManagerCompPtr->CreateTenant(name, description, ownerId, creatorId, parentTenantId);

	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Failed to create tenant");
		return response;
	}

	if (m_membershipManagerCompPtr.IsValid() && !ownerId.isEmpty()){
		m_membershipManagerCompPtr->AddMembership(ownerId, tenantId);
	}

	// The organization exists already: a role that is missing is logged and can be made by hand
	if (m_standardRoleManagerCompPtr.IsValid()){
		m_standardRoleManagerCompPtr->SetUpOrganization(
					tenantId,
					imtgql::GetRequestProductId(gqlRequest),
					imtgql::GetRequestLanguageId(gqlRequest),
					false);
	}

	response.tenantId = tenantId;

	return response;
}


sdl::V1_0::imtauth::CRemoveTenantPayload CTenantManagerControllerComp::OnRemoveTenant(
			const sdl::V1_0::imtauth::CRemoveTenantGqlRequest& removeTenantRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CRemoveTenantPayload response;

	if (!m_tenantManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'TenantManager' was not set", "CTenantManagerControllerComp");
		return response;
	}

	QByteArray tenantId;
	sdl::V1_0::imtauth::RemoveTenantRequestArguments arguments = removeTenantRequest.GetRequestedArguments();
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		response.success = false;
		return response;
	}
	if (!imtbase::isValidUuid(tenantId)){
		response.errorMessage = QStringLiteral("Invalid tenant ID format");
		response.success = false;
		return response;
	}

	QString accessError;
	const imtauth::ITenantInfoUniquePtr removedTenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!CheckTenantRemovalAccess(gqlRequest.GetRequestContext(), removedTenantPtr.GetPtr(), accessError)){
		response.errorMessage = accessError;
		response.success = false;
		return response;
	}

	if (!CheckTenantRemoval(*m_tenantManagerCompPtr, {tenantId}, accessError)){
		response.errorMessage = accessError;
		response.success = false;
		return response;
	}

	const QList<QVariantMap> membershipRemovals = CollectMembershipRemovals(
				*m_membershipManagerCompPtr,
				tenantId,
				removedTenantPtr.IsValid() ? removedTenantPtr->GetTenantName() : QString());

	bool success = m_tenantManagerCompPtr->RemoveTenant(tenantId);

	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to remove tenant");
	}
	else{
		PublishMembershipRemovals(*m_membershipManagerCompPtr, membershipRemovals);
	}

	return response;
}


sdl::V1_0::imtauth::CUpdateTenantPayload CTenantManagerControllerComp::OnUpdateTenant(
			const sdl::V1_0::imtauth::CUpdateTenantGqlRequest& updateTenantRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CUpdateTenantPayload response;

	if (!m_tenantManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'TenantManager' was not set", "CTenantManagerControllerComp");
		return response;
	}

	sdl::V1_0::imtauth::UpdateTenantRequestArguments arguments = updateTenantRequest.GetRequestedArguments();

	QByteArray tenantId;
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		response.success = false;
		return response;
	}
	if (!imtbase::isValidUuid(tenantId)){
		response.errorMessage = QStringLiteral("Invalid tenant ID format");
		response.success = false;
		return response;
	}

	imtauth::ITenantInfoUniquePtr currentTenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!currentTenantPtr.IsValid()){
		response.errorMessage = QStringLiteral("Organization not found");
		response.success = false;
		return response;
	}

	const bool syncsMembers = m_membershipManagerCompPtr.IsValid() && arguments.input->members;
	QSet<QByteArray> newUserIds;
	if (syncsMembers){
		for (const auto& member : *arguments.input->members){
			if (member->id){
				newUserIds << *member->id;
			}
		}
	}

	// Who may change any field gets in, and a member who leaves; each changed field is checked by its own right below
	QString accessError;
	if (!(syncsMembers && IsLeavingTenant(*m_membershipManagerCompPtr, gqlRequest, tenantId, newUserIds)) && !HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				GetEditOrganizationPermissions() + QByteArrayList{s_inviteOrganizationMemberPermission, s_excludeOrganizationMemberPermission},
				accessError)){
		response.errorMessage = accessError;
		response.success = false;
		return response;
	}

	QString permissionError;
	auto checkPermission = [this, &gqlRequest, &tenantId, &permissionError](const QByteArray& permission){
		QString leafError;
		if (HasTenantManageAccess(
					*m_tenantManagerCompPtr.GetPtr(),
					m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
					gqlRequest,
					tenantId,
					{permission},
					leafError)){
			return true;
		}

		permissionError = QStringLiteral("Permission denied: %1").arg(QString::fromUtf8(permission));

		return false;
	};

	// The stored name sent back is no change, even if it was stored before the names were trimmed
	QString name = currentTenantPtr->GetTenantName();
	if (arguments.input->name && *arguments.input->name != name){
		name = NormalizeTenantName(*arguments.input->name);
	}
	if (NormalizeTenantName(name).isEmpty()){
		response.errorMessage = QStringLiteral("Organization name is required");
		response.success = false;
		return response;
	}

	if (name != currentTenantPtr->GetTenantName() && !checkPermission(s_changeOrganizationNamePermission)){
		response.errorMessage = permissionError;
		response.success = false;
		return response;
	}

	if (HasTenantNameConflict(*m_tenantManagerCompPtr.GetPtr(), name, tenantId)){
		response.errorMessage = QStringLiteral("An organization with this name already exists");
		response.success = false;
		return response;
	}

	QString description = currentTenantPtr->GetTenantDescription();
	if (arguments.input->description){
		description = *arguments.input->description;
	}

	if (description != currentTenantPtr->GetTenantDescription() && !checkPermission(s_changeOrganizationDescriptionPermission)){
		response.errorMessage = permissionError;
		response.success = false;
		return response;
	}

	QByteArray ownerId = currentTenantPtr->GetOwnerId();
	const bool updateOwner = arguments.input->ownerId && *arguments.input->ownerId != ownerId;
	if (updateOwner){
		ownerId = *arguments.input->ownerId;

		const imtgql::IGqlContext* ownerContextPtr = gqlRequest.GetRequestContext();
		QString ownerError = QStringLiteral("Membership manager is not configured");
		if (!m_membershipManagerCompPtr.IsValid() || !CheckTenantOwnerChange(
					*m_membershipManagerCompPtr,
					*currentTenantPtr,
					ownerId,
					ownerContextPtr != nullptr ? ownerContextPtr->GetUserId() : QByteArray(),
					IsSuperuserRequest(gqlRequest),
					ownerError)){
			response.errorMessage = ownerError;
			response.success = false;
			return response;
		}

		if (!m_userCollectionCompPtr.IsValid()){
			response.errorMessage = QStringLiteral("User collection is not configured");
			response.success = false;
			return response;
		}

		if (!UserExists(m_userCollectionCompPtr.GetPtr(), ownerId)){
			response.errorMessage = QStringLiteral("Owner user not found");
			response.success = false;
			return response;
		}
	}

	const bool hasPermissions = arguments.input->tenantPermissions.HasValue();
	const QByteArrayList newPermissions = hasPermissions ? arguments.input->tenantPermissions->ToList() : QByteArrayList();
	if (hasPermissions){
		const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
		QString permissionsError;
		if (!CheckTenantPermissionsChange(
					*m_tenantManagerCompPtr.GetPtr(),
					currentTenantPtr->GetCreatorId(),
					currentTenantPtr->GetOwnerId(),
					currentTenantPtr->GetParentTenantId(),
					currentTenantPtr->GetCreatorTenantId(),
					currentTenantPtr->GetTenantPermissions(),
					newPermissions,
					gqlContextPtr != nullptr ? gqlContextPtr->GetUserId() : QByteArray(),
					IsSuperuserRequest(gqlRequest),
					permissionsError)){
			response.errorMessage = permissionsError;
			response.success = false;
			return response;
		}
	}

	imtauth::IAuditLog* auditLogPtr = m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr;

	// The members to sync are read before anything changes
	QSet<QByteArray> currentUserIds;
	QMap<QByteArray, QByteArray> userIdToMembershipId; // userId -> membershipId
	QSet<QByteArray> addedUserIds;
	QSet<QByteArray> keptUserIds;
	if (syncsMembers){
		// A member that was not read would look like a new one, and its removal would be left out
		bool areMembersRead = false;
		for (const QByteArray& msId : m_membershipManagerCompPtr->GetMembershipsByTenant(tenantId, &areMembersRead)){
			imtauth::ITenantMembershipUniquePtr msPtr = m_membershipManagerCompPtr->GetMembership(msId);
			if (!msPtr.IsValid()){
				areMembersRead = false;
				break;
			}

			currentUserIds.insert(msPtr->GetUserId());
			userIdToMembershipId[msPtr->GetUserId()] = msId;
		}

		if (!areMembersRead){
			response.errorMessage = QStringLiteral("The members of the organization could not be read. Try again.");
			response.success = false;
			return response;
		}

		// The owner and the creator are never removed, as in the organization editor
		keptUserIds = newUserIds;
		keptUserIds << ownerId << currentTenantPtr->GetCreatorId();

		const imtgql::IGqlContext* removalContextPtr = gqlRequest.GetRequestContext();
		const QByteArray revokedByUserId = removalContextPtr != nullptr ? removalContextPtr->GetUserId() : QByteArray();

		// As in the organization editor, a member who leaves needs no right
		QSet<QByteArray> excludedUserIds = currentUserIds - keptUserIds;
		excludedUserIds.remove(revokedByUserId);
		addedUserIds = newUserIds - currentUserIds;
		if ((!excludedUserIds.isEmpty() && !checkPermission(s_excludeOrganizationMemberPermission))
					|| (!addedUserIds.isEmpty() && !checkPermission(s_inviteOrganizationMemberPermission))){
			response.errorMessage = permissionError;
			response.success = false;
			return response;
		}

		for (const QByteArray& uid : addedUserIds){
			if (!imtbase::isValidUuid(uid) || (m_userCollectionCompPtr.IsValid() && !UserExists(m_userCollectionCompPtr.GetPtr(), uid))){
				response.errorMessage = QStringLiteral("User '%1' not found").arg(QString::fromUtf8(uid));
				response.success = false;
				return response;
			}
		}

		// A removed member's pending invitations go first, as on the other removal paths. A failure stops before the organization
		// and its members change; the invitations already revoked stay revoked, which takes away no member's access.
		for (const QByteArray& uid : currentUserIds){
			if (keptUserIds.contains(uid) || !m_invitationManagerCompPtr.IsValid()){
				continue;
			}

			// The invitations revoked are written also if another one fails: they stay revoked
			QByteArrayList revokedUserIds;
			const bool areInvitationsRevoked = m_invitationManagerCompPtr->RevokeInvitationsSentBy(tenantId, uid, revokedByUserId, &revokedUserIds);
			for (const QByteArray& revokedUserId : revokedUserIds){
				WriteApplicationAuditMessage(auditLogPtr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_invitationRevoked, revokedUserId);
			}

			if (!areInvitationsRevoked){
				response.errorMessage = QStringLiteral("The invitations a removed member sent could not be revoked. Try again.");
				response.success = false;
				return response;
			}
		}
	}

	// The scope goes first: a refused scope leaves the organization untouched
	const bool isScopeChanged = hasPermissions && m_tenantManagerCompPtr->SetTenantPermissions(tenantId, newPermissions);
	bool success = !hasPermissions || isScopeChanged;
	if (success){
		success = m_tenantManagerCompPtr->UpdateTenant(tenantId, name, description, ownerId, updateOwner);
	}

	// Each change is written as soon as it is made: a later step that fails leaves the earlier ones in the log. Only a real
	// change is written, as a message is never deleted: a request that only syncs the members changes no organization.
	const QByteArrayList currentPermissions = currentTenantPtr->GetTenantPermissions();
	const bool isScopeDifferent = hasPermissions
				&& (QSet<QByteArray>(newPermissions.begin(), newPermissions.end()) != QSet<QByteArray>(currentPermissions.begin(), currentPermissions.end()));
	const bool arePropertiesDifferent = (name != currentTenantPtr->GetTenantName()) || (description != currentTenantPtr->GetTenantDescription());
	if (success && (arePropertiesDifferent || isScopeDifferent)){
		WriteApplicationAuditMessage(auditLogPtr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_organizationChanged, tenantId, name);
	}
	else if (!success && isScopeChanged && isScopeDifferent){
		// Only the scope was changed: the name is the stored one
		WriteApplicationAuditMessage(auditLogPtr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_organizationChanged, tenantId, currentTenantPtr->GetTenantName());
	}

	if (success && updateOwner && ownerId != currentTenantPtr->GetOwnerId()){
		WriteApplicationAuditMessage(auditLogPtr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_ownershipTransferred, ownerId);
	}

	// Sync members with TenantMemberships
	if (success && syncsMembers){
		for (const QByteArray& uid : currentUserIds){
			if (keptUserIds.contains(uid)){
				continue;
			}

			if (!m_membershipManagerCompPtr->RemoveMembership(userIdToMembershipId[uid])){
				response.errorMessage = QStringLiteral("A member could not be removed. Try again.");
				response.success = false;
				return response;
			}

			WriteApplicationAuditMessage(auditLogPtr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_memberRemoved, uid);
		}

		// Add memberships for new users
		for (const QByteArray& uid : addedUserIds){
			if (!m_membershipManagerCompPtr->AddMembership(uid, tenantId).isEmpty()){
				WriteApplicationAuditMessage(auditLogPtr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_memberAdded, uid);
			}
			else if (!m_membershipManagerCompPtr->IsMember(uid, tenantId)){
				// A user another request added meanwhile is a member as wanted
				response.errorMessage = QStringLiteral("A member could not be added. Try again.");
				response.success = false;
				return response;
			}
		}
	}

	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to update tenant");
	}

	return response;
}


sdl::V1_0::imtauth::CSetTenantActivePayload CTenantManagerControllerComp::OnSetTenantActive(
			const sdl::V1_0::imtauth::CSetTenantActiveGqlRequest& setTenantActiveRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CSetTenantActivePayload response;

	if (!m_tenantManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'TenantManager' was not set", "CTenantManagerControllerComp");
		return response;
	}

	QByteArray tenantId;
	bool isActive = false;
	sdl::V1_0::imtauth::SetTenantActiveRequestArguments arguments = setTenantActiveRequest.GetRequestedArguments();
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		response.success = false;
		return response;
	}
	if (!imtbase::isValidUuid(tenantId)){
		response.errorMessage = QStringLiteral("Invalid tenant ID format");
		response.success = false;
		return response;
	}
	if (arguments.input->isActive){
		isActive = *arguments.input->isActive;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				QByteArrayList(),
				accessError)){
		response.errorMessage = accessError;
		response.success = false;
		return response;
	}

	const auto previousTenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	const bool changed = previousTenantPtr.IsValid() && previousTenantPtr->IsActive() != isActive;
	bool success = m_tenantManagerCompPtr->SetTenantActive(tenantId, isActive);

	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to set tenant active state");
	}
	else if (changed){
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, isActive ? imtauth::ApplicationAuditEvents::s_organizationActivated : imtauth::ApplicationAuditEvents::s_organizationDeactivated, tenantId);
	}

	return response;
}


sdl::V1_0::imtauth::CEnsureSystemTenantPayload CTenantManagerControllerComp::OnEnsureSystemTenant(
		const sdl::V1_0::imtauth::CEnsureSystemTenantGqlRequest& /*ensureSystemTenantRequest*/,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CEnsureSystemTenantPayload response;
	
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = contextPtr != nullptr ? contextPtr->GetUserInfo() : nullptr;
	if (userInfoPtr == nullptr || !userInfoPtr->IsAdmin()){
		response.success = false;
		response.errorMessage = QStringLiteral("Access denied: only a system administrator can ensure the System-Tenant");
		return response;
	}
	
	if (!m_tenantManagerCompPtr.IsValid()){
		response.success = false;
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}
	
	bool success = m_tenantManagerCompPtr->EnsureSystemTenant();
	response.success = success;
	response.systemTenantId = m_tenantManagerCompPtr->GetSystemTenantId();
	if (!success){
		response.errorMessage = QStringLiteral("Failed to ensure System-Tenant");
	}
	
	return response;
}


// --- Organizations of partners ---

sdl::V1_0::imtauth::CGetPartnerTenantPayload CTenantManagerControllerComp::OnGetPartnerTenant(
			const sdl::V1_0::imtauth::CGetPartnerTenantGqlRequest& getPartnerTenantRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetPartnerTenantPayload response;

	QString error;
	imtauth::ContractActor actor;
	if (!CheckPartnerAccess(gqlRequest, actor, error)){
		response.errorMessage = error;

		return response;
	}

	const sdl::V1_0::imtauth::GetPartnerTenantRequestArguments arguments = getPartnerTenantRequest.GetRequestedArguments();
	const imtauth::ITenantInfoUniquePtr tenantPtr = ReadPartnerTenant(actor.tenantId, arguments.input->tenantId.value_or(QByteArray()), error);
	if (!tenantPtr.IsValid()){
		response.errorMessage = error;

		return response;
	}

	bool isRead = false;
	const imtauth::ITenantInfoUniquePtr creatorTenantPtr = m_tenantManagerCompPtr->GetTenant(actor.tenantId, &isRead);
	if (!isRead || !creatorTenantPtr.IsValid()){
		response.errorMessage = isRead
				? QStringLiteral("The organization that set this one up no longer exists")
				: QStringLiteral("The organization that set this one up could not be read. Try again.");

		return response;
	}

	sdl::V1_0::imtauth::CPartnerTenantData tenantData;
	tenantData.id = tenantPtr->GetTenantId();
	tenantData.name = tenantPtr->GetTenantName();
	tenantData.description = tenantPtr->GetTenantDescription();
	tenantData.ownerId = tenantPtr->GetOwnerId();
	if (m_userCollectionCompPtr.IsValid()){
		tenantData.ownerName = imtauth::GetUserName(*m_userCollectionCompPtr, tenantPtr->GetOwnerId());
	}

	tenantData.isActive = tenantPtr->IsActive();
	tenantData.tenantPermissions.Emplace().FromList(tenantPtr->GetTenantPermissions());
	tenantData.availablePermissions.Emplace().FromList(creatorTenantPtr->GetTenantPermissions());

	response.tenant = tenantData;

	return response;
}


sdl::V1_0::imtauth::CCreatePartnerTenantPayload CTenantManagerControllerComp::OnCreatePartnerTenant(
			const sdl::V1_0::imtauth::CCreatePartnerTenantGqlRequest& createPartnerTenantRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCreatePartnerTenantPayload response;

	if (!m_contractManagerCompPtr.IsValid() || !m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Contracts are not available on this server");

		return response;
	}

	QString error;
	imtauth::ContractActor actor;
	if (!CheckPartnerAccess(gqlRequest, actor, error)){
		response.errorMessage = error;

		return response;
	}

	// The contract is made and signed for the organization of the session
	const QByteArrayList contractPermissions = {s_editContractsPermission, s_signContractsPermission};
	for (const QByteArray& permission : contractPermissions){
		if (!HasTenantManageAccess(
					*m_tenantManagerCompPtr,
					m_membershipManagerCompPtr.GetPtr(),
					gqlRequest,
					actor.tenantId,
					{permission},
					error)){
			response.errorMessage = error;

			return response;
		}
	}

	const sdl::V1_0::imtauth::CreatePartnerTenantRequestArguments arguments = createPartnerTenantRequest.GetRequestedArguments();
	const sdl::V1_0::imtauth::CCreatePartnerTenantInput& input = *arguments.input;

	const QByteArray suppliedId = input.tenantId.value_or(QByteArray());
	const QUuid parsedId(suppliedId.trimmed());
	if (!suppliedId.isEmpty() && parsedId.isNull()){
		response.errorMessage = QStringLiteral("Invalid tenant ID format");

		return response;
	}

	const QByteArray requestedTenantId = suppliedId.isEmpty() ? QByteArray() : parsedId.toByteArray(QUuid::WithoutBraces);
	QMutexLocker locker(&m_contractManagerCompPtr->GetPartnerSetupMutex());

	if (!requestedTenantId.isEmpty()){
		bool isRead = false;
		const imtauth::ITenantInfoUniquePtr storedTenantPtr = m_tenantManagerCompPtr->GetTenant(requestedTenantId, &isRead);
		if (!isRead){
			response.errorMessage = QStringLiteral("The organization could not be read. Try again.");

			return response;
		}

		if (storedTenantPtr.IsValid()){
			if (storedTenantPtr->GetCreatorTenantId() != actor.tenantId){
				response.errorMessage = QStringLiteral("An organization with this ID already exists");

				return response;
			}

			QByteArray contractId;
			const bool isFound = FindPartnerContract(
						actor,
						storedTenantPtr->GetTenantId(),
						input.partnerRoleId.value_or(QByteArray()),
						contractId,
						error);
			if (isFound && contractId.isEmpty()){
				contractId = CompletePartnerTenant(
							gqlRequest,
							input,
							actor,
							*storedTenantPtr,
							error);
			}

			if (contractId.isEmpty()){
				response.errorMessage = error;

				return response;
			}

			response.tenantId = storedTenantPtr->GetTenantId();
			response.contractId = contractId;

			return response;
		}

		// Told before the other checks: the name may belong to the organization that replaced the removed one
		const bool isRemoved = m_tenantManagerCompPtr->IsRemovedTenantId(requestedTenantId, &isRead);
		if (!isRead){
			response.errorMessage = QStringLiteral("The organization could not be read. Try again.");

			return response;
		}

		if (isRemoved){
			response.errorMessage = QStringLiteral("The organization with this ID was removed. Use a new tenant ID.");

			return response;
		}
	}

	const QString name = NormalizeTenantName(input.name.value_or(QString()));
	const QByteArray ownerId = input.ownerId.value_or(QByteArray());
	if (name.isEmpty()){
		response.errorMessage = QStringLiteral("Organization name is required");

		return response;
	}

	if (!input.tenantPermissions.HasValue()){
		response.errorMessage = QStringLiteral("The permissions of the organization are required");

		return response;
	}

	if (!m_userCollectionCompPtr.IsValid() || !UserExists(m_userCollectionCompPtr.GetPtr(), ownerId)){
		response.errorMessage = QStringLiteral("Owner user not found");

		return response;
	}

	if (HasTenantNameConflict(*m_tenantManagerCompPtr, name, QByteArray())){
		response.errorMessage = QStringLiteral("An organization with this name already exists");

		return response;
	}

	const QByteArrayList permissions = input.tenantPermissions->ToList();
	if (!CheckPartnerTenantPermissions(*m_tenantManagerCompPtr, actor.tenantId, permissions, error)){
		response.errorMessage = error;

		return response;
	}

	const QByteArray tenantId = m_tenantManagerCompPtr->CreatePartnerTenant(
				requestedTenantId,
				name,
				input.description.value_or(QString()),
				ownerId,
				actor.tenantId,
				permissions);
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Failed to create tenant");

		return response;
	}

	QByteArray contractId;
	const imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (tenantPtr.IsValid()){
		contractId = CompletePartnerTenant(
					gqlRequest,
					input,
					actor,
					*tenantPtr,
					error);
	}
	else{
		error = QStringLiteral("The organization could not be read");
	}

	if (contractId.isEmpty()){
		// A second server may have completed the setup or the reply to the insert may have been lost.
		// Do not roll back a signed organization or one whose contracts could not be checked.
		QString lookupError;
		if (!FindPartnerContract(actor, tenantId, input.partnerRoleId.value_or(QByteArray()), contractId, lookupError)){
			response.tenantId = tenantId;
			response.errorMessage = lookupError;

			return response;
		}
		if (!contractId.isEmpty()){
			response.tenantId = tenantId;
			response.contractId = contractId;

			return response;
		}

		// An organization without the contract is of no use and would keep the name
		const QList<QVariantMap> membershipRemovals = CollectMembershipRemovals(*m_membershipManagerCompPtr, tenantId, name);
		if (m_tenantManagerCompPtr->RemoveTenant(tenantId)){
			PublishMembershipRemovals(*m_membershipManagerCompPtr, membershipRemovals);
			response.errorMessage = requestedTenantId.isEmpty() ? error
						: QStringLiteral("%1. The organization was removed. Use a new tenant ID to try again.").arg(error);
		}
		else{
			// The caller is neither its owner nor its creator and cannot remove it, but can complete it
			response.tenantId = tenantId;
			response.errorMessage = QStringLiteral(
						"%1. The organization '%2' was left without a contract. Repeat the request with its ID %3 to complete it, "
						"or ask the superuser to remove it.")
						.arg(error, name, QString(tenantId));
		}

		return response;
	}

	response.tenantId = tenantId;
	response.contractId = contractId;

	return response;
}


sdl::V1_0::imtauth::CSetPartnerTenantPermissionsPayload CTenantManagerControllerComp::OnSetPartnerTenantPermissions(
			const sdl::V1_0::imtauth::CSetPartnerTenantPermissionsGqlRequest& setPartnerTenantPermissionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CSetPartnerTenantPermissionsPayload response;
	response.success = false;

	QString error;
	imtauth::ContractActor actor;
	if (!CheckPartnerAccess(gqlRequest, actor, error)){
		response.errorMessage = error;

		return response;
	}

	const sdl::V1_0::imtauth::SetPartnerTenantPermissionsRequestArguments arguments = setPartnerTenantPermissionsRequest.GetRequestedArguments();
	const imtauth::ITenantInfoUniquePtr tenantPtr = ReadPartnerTenant(actor.tenantId, arguments.input->tenantId.value_or(QByteArray()), error);
	if (!tenantPtr.IsValid()){
		response.errorMessage = error;

		return response;
	}

	// A request without the list must not empty the scope
	if (!arguments.input->tenantPermissions.HasValue()){
		response.errorMessage = QStringLiteral("The permissions of the organization are required");

		return response;
	}

	const QByteArrayList permissions = arguments.input->tenantPermissions->ToList();
	if (!CheckPartnerTenantPermissions(*m_tenantManagerCompPtr, actor.tenantId, permissions, error)){
		response.errorMessage = error;

		return response;
	}

	const QByteArray tenantId = tenantPtr->GetTenantId();
	bool rootStored = false;
	const bool completed = m_tenantManagerCompPtr->SetTenantPermissionsWithStatus(tenantId, permissions, rootStored);
	if (!rootStored){
		response.errorMessage = QStringLiteral("The permissions of the organization could not be changed. Try again.");

		return response;
	}

	// Record the committed scope even if a descendant failed. On retry the root already has these permissions.
	const QByteArrayList previousPermissions = tenantPtr->GetTenantPermissions();
	if (QSet<QByteArray>(permissions.begin(), permissions.end()) != QSet<QByteArray>(previousPermissions.begin(), previousPermissions.end())){
		// Both organizations read about it in their own log
		const QByteArrayList logTenantIds = {actor.tenantId, tenantId};
		for (const QByteArray& logTenantId : logTenantIds){
			WriteApplicationAuditMessage(
						m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr,
						gqlRequest,
						logTenantId,
						imtauth::ApplicationAuditEvents::s_partnerPermissionsChanged,
						tenantId,
						tenantPtr->GetTenantName());
		}
	}

	response.success = completed;
	if (!completed){
		response.errorMessage = QStringLiteral("The organization was saved, but the permissions of its sub-organizations could not be narrowed. Save the organization again to retry.");
	}

	return response;
}


sdl::V1_0::imtauth::CGetConnectionCodeSettingsPayload CTenantManagerControllerComp::OnGetConnectionCodeSettings(
			const sdl::V1_0::imtauth::CGetConnectionCodeSettingsGqlRequest& /*request*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetConnectionCodeSettingsPayload response;
	response.enabled = m_connectionRequestManagerCompPtr.IsValid() && m_connectionRequestManagerCompPtr->AreConnectionCodesEnabled();

	return response;
}


sdl::V1_0::imtauth::CGetConnectionCodePayload CTenantManagerControllerComp::OnGetConnectionCode(
		const sdl::V1_0::imtauth::CGetConnectionCodeGqlRequest& request,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetConnectionCodePayload response;
	
	if (!m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Connection manager is not configured");
		return response;
	}
	
	sdl::V1_0::imtauth::GetConnectionCodeRequestArguments arguments = request.GetRequestedArguments();
	QByteArray tenantId;
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		return response;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				{s_viewOrganizationConnectionCodePermission},
				accessError)){
		response.errorMessage = accessError;
		return response;
	}

	if (!m_connectionRequestManagerCompPtr->AreConnectionCodesEnabled()){
		response.errorMessage = QStringLiteral("Connection codes are switched off");

		return response;
	}
	
	QString connectionCode = m_connectionRequestManagerCompPtr->GetConnectionCode(tenantId);
	bool allowByCode = m_connectionRequestManagerCompPtr->GetAllowConnectionsByCode(tenantId);
	response.connectionCode.Emplace();
	response.connectionCode->connectionCode = connectionCode;
	response.connectionCode->allowConnectionsByCode = allowByCode;
	response.connectionCode->tenantId = tenantId;
	
	return response;
}


sdl::V1_0::imtauth::CRegenerateConnectionCodePayload CTenantManagerControllerComp::OnRegenerateConnectionCode(
		const sdl::V1_0::imtauth::CRegenerateConnectionCodeGqlRequest& request,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CRegenerateConnectionCodePayload response;
	
	if (!m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Connection manager is not configured");
		return response;
	}
	
	sdl::V1_0::imtauth::RegenerateConnectionCodeRequestArguments arguments = request.GetRequestedArguments();
	QByteArray tenantId;
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		return response;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				{s_connectOrganizationPermission},
				accessError)){
		response.errorMessage = accessError;
		return response;
	}
	
	QString newCode = m_connectionRequestManagerCompPtr->RegenerateConnectionCode(tenantId);
	if (newCode.isEmpty()){
		response.errorMessage = QStringLiteral("Failed to regenerate connection code");
	} else {
		response.connectionCode = newCode;
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_connectionCodeRenewed, tenantId);
	}
	
	return response;
}


sdl::V1_0::imtauth::CSetAllowConnectionsByCodePayload CTenantManagerControllerComp::OnSetAllowConnectionsByCode(
		const sdl::V1_0::imtauth::CSetAllowConnectionsByCodeGqlRequest& request,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CSetAllowConnectionsByCodePayload response;
	
	if (!m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Connection manager is not configured");
		return response;
	}
	
	sdl::V1_0::imtauth::SetAllowConnectionsByCodeRequestArguments arguments = request.GetRequestedArguments();
	QByteArray tenantId;
	bool allow = true;
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (arguments.input->allow){
		allow = *arguments.input->allow;
	}
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		return response;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				{s_connectOrganizationPermission},
				accessError)){
		response.errorMessage = accessError;
		return response;
	}
	
	bool success = m_connectionRequestManagerCompPtr->SetAllowConnectionsByCode(tenantId, allow);
	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to update allow connections setting");
	}
	else{
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_connectionsByCodeChanged, tenantId,
					allow ? QStringLiteral("Connections by the code allowed") : QStringLiteral("Connections by the code forbidden"));
	}
	
	return response;
}


sdl::V1_0::imtauth::CCreateConnectionRequestPayload CTenantManagerControllerComp::OnCreateConnectionRequest(
		const sdl::V1_0::imtauth::CCreateConnectionRequestGqlRequest& request,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCreateConnectionRequestPayload response;
	
	if (!m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Connection manager is not configured");
		return response;
	}
	
	sdl::V1_0::imtauth::CreateConnectionRequestRequestArguments arguments = request.GetRequestedArguments();
	QByteArray sourceTenantId;
	QString connectionCode;
	QByteArray targetTenantId;
	QString message;
	if (arguments.input->sourceTenantId){
		sourceTenantId = *arguments.input->sourceTenantId;
	}
	if (arguments.input->connectionCode){
		connectionCode = *arguments.input->connectionCode;
	}
	if (arguments.input->targetTenantId){
		targetTenantId = *arguments.input->targetTenantId;
	}
	if (arguments.input->message){
		message = *arguments.input->message;
	}

	if (sourceTenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Source tenant ID is required");
		return response;
	}

	// By the code of the organization, or to an organization found in the directory
	if (connectionCode.isEmpty() == targetTenantId.isEmpty()){
		response.errorMessage = QStringLiteral("A connection is requested by a connection code or to an organization of the directory");
		return response;
	}
	if (!imtbase::isValidUuid(sourceTenantId)){
		response.errorMessage = QStringLiteral("Invalid source tenant ID format");
		return response;
	}
	if (m_tenantManagerCompPtr.IsValid()){
		imtauth::ITenantInfoUniquePtr sourceTenantPtr = m_tenantManagerCompPtr->GetTenant(sourceTenantId);
		if (!sourceTenantPtr.IsValid()){
			response.errorMessage = QStringLiteral("Source tenant not found");
			return response;
		}

		QString accessError;
		if (!HasTenantManageAccess(
					*m_tenantManagerCompPtr.GetPtr(),
					m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
					gqlRequest,
					sourceTenantId,
					{s_connectOrganizationPermission},
					accessError)){
			response.errorMessage = accessError;
			return response;
		}
	}
	
	QString refusalReason;
	const QByteArray requestId = targetTenantId.isEmpty()
				? m_connectionRequestManagerCompPtr->CreateConnectionRequest(sourceTenantId, connectionCode, message, &refusalReason)
				: m_connectionRequestManagerCompPtr->CreateConnectionRequestToTenant(sourceTenantId, targetTenantId, message, &refusalReason);
	if (requestId.isEmpty()){
		response.errorMessage = refusalReason.isEmpty() ? QStringLiteral("Failed to create connection request") : refusalReason;
	} else {
		response.requestId = requestId;
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, sourceTenantId, imtauth::ApplicationAuditEvents::s_connectionRequested, targetTenantId.isEmpty() ? requestId : targetTenantId);
	}
	
	return response;
}


sdl::V1_0::imtauth::CApproveConnectionRequestPayload CTenantManagerControllerComp::OnApproveConnectionRequest(
		const sdl::V1_0::imtauth::CApproveConnectionRequestGqlRequest& request,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CApproveConnectionRequestPayload response;
	
	if (!m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Connection manager is not configured");
		return response;
	}
	
	sdl::V1_0::imtauth::ApproveConnectionRequestRequestArguments arguments = request.GetRequestedArguments();
	QByteArray requestId;
	QByteArray tenantId;
	if (arguments.input->requestId){
		requestId = *arguments.input->requestId;
	}
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		return response;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				{s_connectOrganizationPermission},
				accessError)){
		response.errorMessage = accessError;
		return response;
	}
	
	QByteArray connectionId = m_connectionRequestManagerCompPtr->ApproveConnectionRequest(requestId, tenantId);
	if (connectionId.isEmpty()){
		response.errorMessage = QStringLiteral("Failed to approve connection request");
	} else {
		response.connectionId = connectionId;
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_connectionApproved, connectionId);
	}
	
	return response;
}


sdl::V1_0::imtauth::CRejectConnectionRequestPayload CTenantManagerControllerComp::OnRejectConnectionRequest(
		const sdl::V1_0::imtauth::CRejectConnectionRequestGqlRequest& request,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CRejectConnectionRequestPayload response;
	
	if (!m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Connection manager is not configured");
		return response;
	}
	
	sdl::V1_0::imtauth::RejectConnectionRequestRequestArguments arguments = request.GetRequestedArguments();
	QByteArray requestId;
	QByteArray tenantId;
	if (arguments.input->requestId){
		requestId = *arguments.input->requestId;
	}
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		return response;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				{s_connectOrganizationPermission},
				accessError)){
		response.errorMessage = accessError;
		return response;
	}
	
	bool success = m_connectionRequestManagerCompPtr->RejectConnectionRequest(requestId, tenantId);
	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to reject connection request");
	}
	else{
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_connectionRejected, requestId);
	}
	
	return response;
}


sdl::V1_0::imtauth::CCancelConnectionRequestPayload CTenantManagerControllerComp::OnCancelConnectionRequest(
		const sdl::V1_0::imtauth::CCancelConnectionRequestGqlRequest& request,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCancelConnectionRequestPayload response;
	
	if (!m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Connection manager is not configured");
		return response;
	}
	
	sdl::V1_0::imtauth::CancelConnectionRequestRequestArguments arguments = request.GetRequestedArguments();
	QByteArray requestId;
	QByteArray tenantId;
	if (arguments.input->requestId){
		requestId = *arguments.input->requestId;
	}
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		return response;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				tenantId,
				{s_connectOrganizationPermission},
				accessError)){
		response.errorMessage = accessError;
		return response;
	}
	
	bool success = m_connectionRequestManagerCompPtr->CancelConnectionRequest(requestId, tenantId);
	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to cancel connection request");
	}
	else{
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_connectionRequestCancelled, requestId);
	}
	
	return response;
}


sdl::V1_0::imtauth::CGetAddressBookPayload CTenantManagerControllerComp::OnGetAddressBook(
			const sdl::V1_0::imtauth::CGetAddressBookGqlRequest& request,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetAddressBookPayload response;

	const sdl::V1_0::imtauth::GetAddressBookRequestArguments arguments = request.GetRequestedArguments();
	const sdl::V1_0::imtauth::CGetAddressBookInput input = arguments.input ? *arguments.input : sdl::V1_0::imtauth::CGetAddressBookInput();

	imtauth::AddressBookListRequest listRequest;
	listRequest.tenantId = input.tenantId.value_or(QByteArray());
	listRequest.text = input.text.value_or(QString());
	listRequest.partnerIds = imtsdl::FromElementList(input.partnerIds);
	listRequest.offset = qMax(0, input.offset.value_or(0));
	listRequest.count = input.count.has_value() ? qBound(0, *input.count, s_maxAddressBookPageSize) : s_maxAddressBookPageSize;

	if (listRequest.tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");

		return response;
	}

	if (!imtbase::isValidUuid(listRequest.tenantId)){
		response.errorMessage = QStringLiteral("Invalid tenant ID format");

		return response;
	}

	if (listRequest.partnerIds.size() > s_maxAddressBookPageSize){
		response.errorMessage = QStringLiteral("Too many organizations");

		return response;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");

		return response;
	}

	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				listRequest.tenantId,
				{s_viewOrganizationConnectionsPermission},
				accessError)){
		response.errorMessage = accessError;

		return response;
	}

	imtauth::AddressBookPage page;
	if (!m_addressBookProviderCompPtr.IsValid() || !m_addressBookProviderCompPtr->ListAddressBook(listRequest, page)){
		response.errorMessage = QStringLiteral("The address book could not be read");

		return response;
	}

	response.totalCount = page.totalCount;
	response.incomingRequestCount = page.incomingRequestCount;
	response.entries.Emplace();
	for (const imtauth::AddressBookEntry& entry : std::as_const(page.entries)){
		sdl::V1_0::imtauth::CAddressBookEntry entryData;
		switch (entry.kind){
		case imtauth::AddressBookEntry::K_INCOMING_REQUEST:
			entryData.kind = sdl::V1_0::imtauth::AddressBookEntryKind::IncomingRequest;
			break;
		case imtauth::AddressBookEntry::K_OUTGOING_REQUEST:
			entryData.kind = sdl::V1_0::imtauth::AddressBookEntryKind::OutgoingRequest;
			break;
		default:
			entryData.kind = sdl::V1_0::imtauth::AddressBookEntryKind::Partner;
			break;
		}

		const bool isPartner = entry.kind == imtauth::AddressBookEntry::K_PARTNER;
		entryData.id = isPartner ? QByteArrayLiteral("connection:") + entry.connectionId : QByteArrayLiteral("request:") + entry.requestId;
		if (isPartner){
			entryData.connectionId = entry.connectionId;
		}
		else{
			entryData.requestId = entry.requestId;
		}
		entryData.partnerId = entry.partnerId;
		entryData.partnerName = entry.partnerName;
		entryData.isSetUpByOrganization = entry.isSetUpByOrganization;
		entryData.message = entry.message;
		entryData.since = entry.since;

		response.entries->push_back(entryData);
	}

	return response;
}


sdl::V1_0::imtauth::CRemoveConnectionPayload CTenantManagerControllerComp::OnRemoveConnection(
		const sdl::V1_0::imtauth::CRemoveConnectionGqlRequest& request,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CRemoveConnectionPayload response;
	
	if (!m_connectionRequestManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Connection manager is not configured");
		return response;
	}
	
	sdl::V1_0::imtauth::RemoveConnectionRequestArguments arguments = request.GetRequestedArguments();
	QByteArray connectionId;
	QByteArray tenantId;
	if (arguments.input->connectionId){
		connectionId = *arguments.input->connectionId;
	}
	if (arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	if (tenantId.isEmpty()){
		response.errorMessage = QStringLiteral("Tenant ID is required");
		response.success = false;
		return response;
	}

	if (m_tenantManagerCompPtr.IsValid()){
		QString accessError;
		if (!HasTenantManageAccess(
					*m_tenantManagerCompPtr.GetPtr(),
					m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
					gqlRequest,
					tenantId,
					{s_removeOrganizationConnectionPermission},
					accessError)){
			response.errorMessage = accessError;
			response.success = false;
			return response;
		}
	}
	
	// The access check above is for the given organization: the connection must be its own and active before anything ends
	imtauth::TenantConnection connection;
	if (!m_connectionRequestManagerCompPtr->GetConnection(connectionId, connection)
				|| (connection.tenantAId != tenantId && connection.tenantBId != tenantId)
				|| connection.status != imtauth::TenantConnection::S_ACTIVE){
		response.success = false;
		response.errorMessage = QStringLiteral("Failed to remove connection");
		return response;
	}

	// The contracts do not depend on the address book: they stay
	bool success = m_connectionRequestManagerCompPtr->RemoveConnection(connectionId, tenantId);
	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to remove connection");
	}
	else{
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_connectionRemoved, connectionId);
	}
	
	return response;
}


sdl::V1_0::imtauth::CGetAuditMessagesPayload CTenantManagerControllerComp::OnGetAuditMessages(
			const sdl::V1_0::imtauth::CGetAuditMessagesGqlRequest& getAuditMessagesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetAuditMessagesPayload response;

	if (!m_auditLogCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Audit log is not configured");
		return response;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Tenant manager is not configured");
		return response;
	}

	const sdl::V1_0::imtauth::GetAuditMessagesRequestArguments arguments = getAuditMessagesRequest.GetRequestedArguments();
	const sdl::V1_0::imtauth::CGetAuditMessagesInput input = arguments.input ? *arguments.input : sdl::V1_0::imtauth::CGetAuditMessagesInput();

	imtauth::IAuditLog::Query query;
	query.tenantId = input.tenantId.value_or(QByteArray());
	query.logTypeId = input.logType.value_or(QString()).toUtf8();
	if (query.tenantId.isEmpty() || !imtbase::isValidUuid(query.tenantId)){
		response.errorMessage = QStringLiteral("Invalid tenant ID format");
		return response;
	}

	if (query.logTypeId.isEmpty()){
		response.errorMessage = QStringLiteral("The type of the log is required");
		return response;
	}

	// The security events need their own permission, every other log type the one of the application log
	const QByteArray requiredPermission = (query.logTypeId == imtauth::AuditLogTypes::s_security)
				? s_viewOrganizationSecurityAuditPermission
				: s_viewOrganizationAuditPermission;
	QString accessError;
	if (!HasTenantManageAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				m_membershipManagerCompPtr.IsValid() ? m_membershipManagerCompPtr.GetPtr() : nullptr,
				gqlRequest,
				query.tenantId,
				{requiredPermission},
				accessError)){
		response.errorMessage = accessError;
		return response;
	}

	const int minCategory = qBound(int(istd::IInformationProvider::IC_NONE), input.minCategory.value_or(0), int(istd::IInformationProvider::IC_CRITICAL));
	query.minCategory = istd::IInformationProvider::InformationCategory(minCategory);
	query.text = input.text.value_or(QString());

	static const QMap<QString, imtauth::IAuditLog::Period> s_periods = {
		{QStringLiteral("Hour"), imtauth::IAuditLog::P_HOUR},
		{QStringLiteral("Day"), imtauth::IAuditLog::P_DAY},
		{QStringLiteral("Week"), imtauth::IAuditLog::P_WEEK},
		{QStringLiteral("Month"), imtauth::IAuditLog::P_MONTH},
		{QStringLiteral("Year"), imtauth::IAuditLog::P_YEAR}
	};
	const QString period = input.period.value_or(QString());
	if (!period.isEmpty() && !s_periods.contains(period)){
		response.errorMessage = QStringLiteral("Unknown period '%1'").arg(period);
		return response;
	}

	query.period = s_periods.value(period, imtauth::IAuditLog::P_ALL);

	// A page is limited, so a request cannot read the whole log at once
	const int maxCount = 500;
	const int offset = qMax(0, input.offset.value_or(0));
	const int count = (input.count.value_or(0) > 0) ? qMin(*input.count, maxCount) : maxCount;

	imtauth::IAuditLog::AuditMessages messages;
	int totalCount = 0;
	if (!m_auditLogCompPtr->GetAuditMessages(query, offset, count, messages, &totalCount)){
		response.errorMessage = QStringLiteral("The audit log could not be read");
		return response;
	}

	response.totalCount = totalCount;
	response.messages.Emplace();

	// The actors and the subjects given by the object ID of a user are shown by the name; a login is readable as it is
	QMap<QByteArray, QString> userNames;
	if (m_userCollectionCompPtr.IsValid()){
		QSet<QByteArray> ids;
		for (const auto& messagePtr : std::as_const(messages)){
			if (messagePtr.IsValid()){
				for (const QByteArray& id : {messagePtr->GetActorId(), messagePtr->GetSubjectId()}){
					if (imtbase::isValidUuid(id)){
						ids.insert(id);
					}
				}
			}
		}

		const auto users = ReadObjectsById(*m_userCollectionCompPtr, ids.values());
		for (auto it = users.cbegin(); it != users.cend(); ++it){
			const auto* userPtr = dynamic_cast<const imtauth::IUserInfo*>(it.value().GetPtr());
			if (userPtr != nullptr){
				userNames.insert(it.key(), userPtr->GetName());
			}
		}
	}

	for (const imtauth::IAuditLog::AuditMessagePtr& messagePtr : std::as_const(messages)){
		if (!messagePtr.IsValid()){
			continue;
		}

		sdl::V1_0::imtauth::CAuditMessage data;
		data.id = QByteArray::number(offset + int(response.messages->size()));
		data.logType = QString::fromUtf8(messagePtr->GetLogTypeId());
		data.category = int(messagePtr->GetInformationCategory());
		data.eventId = QString::fromUtf8(messagePtr->GetEventId());
		data.text = messagePtr->GetInformationDescription();
		data.source = messagePtr->GetInformationSource();
		data.actorId = QString::fromUtf8(messagePtr->GetActorId());
		data.subjectId = QString::fromUtf8(messagePtr->GetSubjectId());
		data.productId = QString::fromUtf8(messagePtr->GetProductId());
		data.isFailure = messagePtr->IsFailure();
		data.time = messagePtr->GetInformationTimeStamp().toUTC().toString(Qt::ISODateWithMs);

		data.actorName = userNames.value(messagePtr->GetActorId());
		data.subjectName = userNames.value(messagePtr->GetSubjectId());

		response.messages->push_back(data);
	}

	return response;
}


// private methods

bool CTenantManagerControllerComp::CheckPartnerAccess(const ::imtgql::CGqlRequest& gqlRequest, imtauth::ContractActor& actor, QString& errorMessage) const
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr == nullptr || !CanCreateOrganization(*contextPtr)){
		errorMessage = QStringLiteral("Permission denied: /OrganizationManagement/Add");

		return false;
	}

	if (contextPtr->GetTenantId().isEmpty()){
		errorMessage = QStringLiteral("The organization of a partner is managed from the organization that sets it up. Switch to that organization first.");

		return false;
	}

	actor.tenantId = contextPtr->GetTenantId();
	actor.userId = contextPtr->GetUserId();
	actor.userName = contextPtr->GetUserInfo()->GetName();
	actor.productId = imtgql::GetRequestProductId(gqlRequest);

	return true;
}


imtauth::ITenantInfoUniquePtr CTenantManagerControllerComp::ReadPartnerTenant(const QByteArray& creatorTenantId, const QByteArray& tenantId, QString& errorMessage) const
{
	const QUuid id(tenantId.trimmed());
	if (id.isNull()){
		errorMessage = QStringLiteral("Invalid tenant ID format");

		return imtauth::ITenantInfoUniquePtr();
	}

	bool isRead = false;
	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(id.toByteArray(QUuid::WithoutBraces), &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The organization could not be read. Try again.");

		return imtauth::ITenantInfoUniquePtr();
	}

	// Whether an organization set up by another one exists is not told
	if (!tenantPtr.IsValid() || tenantPtr->GetCreatorTenantId() != creatorTenantId){
		errorMessage = QStringLiteral("Organization not found");

		return imtauth::ITenantInfoUniquePtr();
	}

	return tenantPtr;
}


bool CTenantManagerControllerComp::FindPartnerContract(
			const imtauth::ContractActor& actor,
			const QByteArray& partnerTenantId,
			const QByteArray& partnerRoleId,
			QByteArray& contractId,
			QString& errorMessage) const
{
	contractId.clear();

	bool isRead = false;
	const imtauth::ContractInfoList contracts = m_contractManagerCompPtr->GetContractsOfParty(partnerTenantId, QByteArray(), &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The contracts of the organization could not be read. Try again.");

		return false;
	}

	const QByteArray setupId = imtauth::GetPartnerSetupContractId(partnerTenantId);
	bool isBound = false;
	bool isSetupOver = false;
	imtauth::IContractInfoSharedPtr laterContractPtr;
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const imtauth::IContractInfoSharedPtr& contractPtr : contracts){
		const imtauth::IContractInfo::Parties parties = contractPtr->GetParties();
		const int partnerIndex = imtauth::FindContractParty(parties, partnerTenantId);
		if (partnerIndex < 0){
			continue;
		}

		const imtauth::IContractInfo::Party& partner = parties[partnerIndex];
		const bool isSetup = contractPtr->GetContractId() == setupId;
		const bool isInForce = imtauth::IsContractInForce(*contractPtr, now);
		const bool isRequested = contractPtr->GetInitiatorTenantId() == actor.tenantId
					&& contractPtr->GetProductId() == actor.productId
					&& partner.roleId == partnerRoleId;
		if (isSetup && isInForce && isRequested){
			contractId = setupId;

			return true;
		}

		if (isSetup){
			isSetupOver = contractPtr->GetSignedAt().isValid() && !isInForce;
		}
		else if (isInForce && isRequested && parties.size() == 2
					&& imtauth::FindContractParty(parties, actor.tenantId) >= 0
					&& (!laterContractPtr.IsValid() || laterContractPtr->GetSignedAt() < contractPtr->GetSignedAt())){
			laterContractPtr = contractPtr;
		}

		// What a failed setup withdrew; an offer the partner refused stays refused
		const bool isRefused = partner.state == imtauth::IContractInfo::PS_DECLINED || partner.state == imtauth::IContractInfo::PS_CHANGES_REQUESTED;
		if (!contractPtr->GetCancelledAt().isValid() || isRefused){
			isBound = true;
		}
	}

	// The parties replaced the setup contract that is over with one both of them signed
	if (isSetupOver && laterContractPtr.IsValid()){
		contractId = laterContractPtr->GetContractId();

		return true;
	}

	if (isBound){
		errorMessage = QStringLiteral("The organization is set up already, but has no such contract in force. Offer it a contract.");
	}

	return !isBound;
}


QByteArray CTenantManagerControllerComp::CompletePartnerTenant(
			const ::imtgql::CGqlRequest& gqlRequest,
			const sdl::V1_0::imtauth::CCreatePartnerTenantInput& input,
			const imtauth::ContractActor& actor,
			const imtauth::ITenantInfo& partnerTenant,
			QString& errorMessage) const
{
	const QByteArray partnerTenantId = partnerTenant.GetTenantId();
	const QByteArray ownerId = partnerTenant.GetOwnerId();
	if (!m_membershipManagerCompPtr->FindMembership(ownerId, partnerTenantId).IsValid()
				&& m_membershipManagerCompPtr->AddMembership(ownerId, partnerTenantId).isEmpty()){
		errorMessage = QStringLiteral("The owner could not be made a member of the organization");

		return QByteArray();
	}

	const QByteArray contractId = ConcludePartnerContract(
				input,
				actor,
				partnerTenantId,
				errorMessage);
	if (contractId.isEmpty()){
		return QByteArray();
	}

	WriteApplicationAuditMessage(
				m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr,
				gqlRequest,
				actor.tenantId,
				imtauth::ApplicationAuditEvents::s_partnerOrganizationCreated,
				partnerTenantId,
				partnerTenant.GetTenantName());

	if (m_standardRoleManagerCompPtr.IsValid()){
		m_standardRoleManagerCompPtr->SetUpOrganization(
					partnerTenantId,
					imtgql::GetRequestProductId(gqlRequest),
					imtgql::GetRequestLanguageId(gqlRequest),
					true);
	}

	return contractId;
}


QByteArray CTenantManagerControllerComp::ConcludePartnerContract(
			const sdl::V1_0::imtauth::CCreatePartnerTenantInput& input,
			const imtauth::ContractActor& actor,
			const QByteArray& partnerTenantId,
			QString& errorMessage) const
{
	// Only an organization of the address book becomes a party
	if (m_connectionRequestManagerCompPtr->EnsureConnection(actor.tenantId, partnerTenantId).isEmpty()){
		errorMessage = QStringLiteral("The organizations could not be connected");

		return QByteArray();
	}

	imtauth::IContractInfo::Party ownParty;
	ownParty.tenantId = actor.tenantId;
	ownParty.roleId = input.roleId.value_or(QByteArray());

	imtauth::IContractInfo::Party partnerParty;
	partnerParty.tenantId = partnerTenantId;
	partnerParty.roleId = input.partnerRoleId.value_or(QByteArray());

	imtauth::IContractInfo::Link link;
	link.tenantAId = actor.tenantId;
	link.tenantBId = partnerTenantId;

	// Neither a term nor an end: the contract is in force until a party leaves it
	const QString contractName = input.contractName.value_or(QString()).trimmed();
	imtauth::CContractInfo draft;
	draft.SetName(contractName.isEmpty() ? input.name.value_or(QString()) : contractName);
	draft.SetTypeId(input.contractTypeId.value_or(QByteArray()));
	draft.SetParties({ownParty, partnerParty});
	draft.SetLinks({link});

	// Both signatures are prepared in memory and stored together with the agreement.
	const imtauth::ITenantInfoUniquePtr creatorTenantPtr = m_tenantManagerCompPtr->GetTenant(actor.tenantId);
	imtauth::ContractSignatureRequest partnerSignature;
	partnerSignature.position = QStringLiteral("Signed by the organization that set the partner up: %1")
				.arg(creatorTenantPtr.IsValid() ? creatorTenantPtr->GetTenantName() : QString(actor.tenantId));

	return m_contractManagerCompPtr->ConcludePartnerContract(actor, draft, partnerTenantId, partnerSignature, errorMessage);
}


} // namespace imtauthgql
