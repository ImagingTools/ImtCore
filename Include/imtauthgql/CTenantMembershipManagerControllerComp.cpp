// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CTenantMembershipManagerControllerComp.h>

// STL includes
#include <algorithm>

// Qt includes
#include <QtCore/QSet>

// ImtCore includes
#include <imtgql/imtgql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/TenantMemberships.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Permissions.h>
#include <imtauth/ITenantInfo.h>
#include <imtauth/DelegatedTenantAccessUtils.h>
#include <imtauth/imtauth.h>
#include <imtgql/IGqlContext.h>
#include <imtbase/imtbase.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/TenantAccess.h>
#include <imtauthgql/AuditLogAccess.h>
#include <imtauth/AuditLog.h>
#include <iqt/ITranslationManager.h>


namespace
{


// The most rows of the members one answer gives
constexpr int s_maxMemberPageSize = 500;


QByteArray ContextUserId(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	return contextPtr != nullptr ? contextPtr->GetUserId() : QByteArray();
}


QByteArray ContextTenantId(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	return contextPtr != nullptr ? contextPtr->GetTenantId() : QByteArray();
}


sdl::V1_0::imtauth::CTenantInvitationData ToTenantInvitationData(
		const imtauth::ITenantInvitation& invitation,
		imtauth::ITenantInvitation::TenantInvitationStatus status)
{
	sdl::V1_0::imtauth::CTenantInvitationData data;
	data.id = invitation.GetInvitationId();
	data.userId = invitation.GetUserId();
	data.tenantId = invitation.GetTenantId();
	data.status = static_cast<sdl::V1_0::imtauth::TenantInvitationStatus>(status);
	data.invitedByUserId = invitation.GetInvitedByUserId();
	data.createdAt = invitation.GetCreatedAt();
	data.updatedAt = invitation.GetUpdatedAt();
	data.expiresAt = invitation.GetExpiresAt();
	data.acceptedAt = invitation.GetAcceptedAt();
	data.rejectedAt = invitation.GetRejectedAt();
	data.revokedAt = invitation.GetRevokedAt();
	data.revokedByUserId = invitation.GetRevokedByUserId();
	data.lastSentAt = invitation.GetLastSentAt();
	return data;
}


/**
	Check if the user has access to perform tenant operations.
	Owner and creator always have access.
	Non-owners and non-creators must be active members of the tenant.
*/
bool HasTenantAccess(
		const imtauth::ITenantManager& tenantManager,
		const imtauth::ITenantMembershipManager& membershipManager,
		const QByteArray& userId,
		const QByteArray& contextTenantId,
		const QByteArray& tenantId)
{
	// If tenant context is selected, operations are limited strictly to that tenant.
	if (!contextTenantId.isEmpty() && contextTenantId != tenantId){
		return false;
	}

	// Owner and creator bypass membership checks
	imtauth::ITenantInfoUniquePtr tenantPtr = tenantManager.GetTenant(tenantId);
	if (tenantPtr.IsValid() && (tenantPtr->GetOwnerId() == userId || tenantPtr->GetCreatorId() == userId)){
		return true;
	}

	// Non-owners and non-creators must be active members of the tenant.
	return membershipManager.IsMember(userId, tenantId);
}


/**
	Check if the user can manage members (create invitations, remove members, change roles).
	Owner and Creator always have access; active members with relevant org permissions are also allowed.
*/
bool CanManageMembers(
		const imtauth::ITenantManager& tenantManager,
		const imtauth::ITenantMembershipManager& membershipManager,
		const QByteArray& userId,
		const QByteArray& tenantId)
{
	// Owner and Creator always can manage
	imtauth::ITenantInfoUniquePtr tenantPtr = tenantManager.GetTenant(tenantId);
	if (tenantPtr.IsValid()){
		if (tenantPtr->GetOwnerId() == userId || tenantPtr->GetCreatorId() == userId){
			return true;
		}
	}

	// Check via organization permissions (replacing Admin env role)
	imtauth::ITenantMembershipUniquePtr msPtr = membershipManager.FindMembership(userId, tenantId);
	return msPtr.IsValid() && msPtr->IsActive()
				&& imtauthgql::HasAnyOrganizationPermission(msPtr->GetOrganizationPermissions(), imtauthgql::GetEditOrganizationMemberPermissions());
}


/**
	Check the organization permission of a member. Call it after HasDelegatedTenantAccess: the owner and the creator
	need no permission, and a user who is not a member got there by delegated access.
*/
bool HoldsOrganizationPermission(
		const imtauth::ITenantManager& tenantManager,
		const imtauth::ITenantMembershipManager& membershipManager,
		const QByteArray& userId,
		const QByteArray& tenantId,
		const QByteArray& permission)
{
	imtauth::ITenantInfoUniquePtr tenantPtr = tenantManager.GetTenant(tenantId);
	if (tenantPtr.IsValid() && (tenantPtr->GetOwnerId() == userId || tenantPtr->GetCreatorId() == userId)){
		return true;
	}

	imtauth::ITenantMembershipUniquePtr msPtr = membershipManager.FindMembership(userId, tenantId);
	if (!msPtr.IsValid()){
		return true;
	}

	return msPtr->IsActive() && imtauthgql::HasAnyOrganizationPermission(msPtr->GetOrganizationPermissions(), {permission});
}


bool CanViewUserMemberships(
		const imtauth::ITenantManager& tenantManager,
		const imtauth::ITenantMembershipManager& membershipManager,
		const QByteArray& contextUserId,
		const QByteArray& contextTenantId,
		const QByteArray& targetUserId)
{
	const QByteArrayList targetMembershipIds = membershipManager.GetMembershipsByUser(targetUserId);
	for (const QByteArray& membershipId : targetMembershipIds){
		imtauth::ITenantMembershipUniquePtr membershipPtr = membershipManager.GetMembership(membershipId);
		if (!membershipPtr.IsValid() || !membershipPtr->IsActive()){
			continue;
		}

		const QByteArray tenantId = membershipPtr->GetTenantId();
		if (!contextTenantId.isEmpty() && contextTenantId != tenantId){
			continue;
		}

		if (CanManageMembers(tenantManager, membershipManager, contextUserId, tenantId)){
			return true;
		}
	}

	return false;
}


void CollectFeaturePaths(const imtlic::IFeatureInfo& featureInfo, QSet<QByteArray>& paths)
{
	paths.insert(imtlic::CalculateFeaturePath(featureInfo));

	for (const imtlic::IFeatureInfo::FeatureInfoPtr& subFeaturePtr : featureInfo.GetSubFeatures()){
		if (subFeaturePtr.IsValid()){
			CollectFeaturePaths(*subFeaturePtr, paths);
		}
	}
}


void CollectLeafPaths(const imtlic::IFeatureInfo& featureInfo, QByteArrayList& paths)
{
	const imtlic::IFeatureInfo::FeatureInfoList& subFeatures = featureInfo.GetSubFeatures();
	if (subFeatures.isEmpty()){
		paths.append(imtlic::CalculateFeaturePath(featureInfo));

		return;
	}

	for (const imtlic::IFeatureInfo::FeatureInfoPtr& subFeaturePtr : subFeatures){
		if (subFeaturePtr.IsValid()){
			CollectLeafPaths(*subFeaturePtr, paths);
		}
	}
}


/**
	The permissions of an administrator: every leaf of the tree but the change of the permissions,
	so only the owner and the creator appoint administrators.
*/
QByteArrayList GetAdministratorPermissions(const imtlic::IFeatureInfoProvider& provider)
{
	QByteArrayList paths;
	for (const QByteArray& featureId : provider.GetFeatureList().GetElementIds()){
		imtlic::IFeatureInfoSharedPtr featurePtr = provider.GetFeatureInfo(featureId);
		if (featurePtr.IsValid()){
			CollectLeafPaths(*featurePtr, paths);
		}
	}

	paths.removeAll(imtauthgql::s_changeOrganizationPermissionsPermission);

	return paths;
}


/**
	Find a permission the actor would give without holding it; the permissions the member already holds stay.
*/
QByteArray FindPermissionBeyondActor(const QByteArrayList& actorPermissions, const QByteArrayList& memberPermissions, const QByteArrayList& newPermissions)
{
	for (const QByteArray& permission : newPermissions){
		if (!memberPermissions.contains(permission) && !imtauth::HasPermission(actorPermissions, permission)){
			return permission;
		}
	}

	return QByteArray();
}


QSet<QByteArray> GetOrganizationPermissionPaths(const imtlic::IFeatureInfoProvider& provider)
{
	QSet<QByteArray> paths;
	for (const QByteArray& featureId : provider.GetFeatureList().GetElementIds()){
		imtlic::IFeatureInfoSharedPtr featurePtr = provider.GetFeatureInfo(featureId);
		if (featurePtr.IsValid()){
			CollectFeaturePaths(*featurePtr, paths);
		}
	}

	return paths;
}


} // anonymous namespace


namespace imtauthgql
{


// protected methods

// reimplemented (sdl::V1_0::imtauth::CTenantMembershipsGqlHandlerCompBase)

sdl::V1_0::imtauth::CGetMembershipsByTenantPayload CTenantMembershipManagerControllerComp::OnGetMembershipsByTenant(
	const sdl::V1_0::imtauth::CGetMembershipsByTenantGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetMembershipsByTenantPayload response;

	if (!m_invitationManagerCompPtr.IsValid() || !m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'InvitationManager' or 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray tenantId;
	sdl::V1_0::imtauth::GetMembershipsByTenantRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	if (!CanViewMembers(gqlRequest, tenantId)){
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	QByteArrayList ids = m_membershipManagerCompPtr->GetMembershipsByTenant(tenantId);
	response.membershipIds.Emplace();
	for (const auto& id : ids){
		response.membershipIds->push_back(id);
	}

	return response;
}


sdl::V1_0::imtauth::CGetMembershipsByUserPayload CTenantMembershipManagerControllerComp::OnGetMembershipsByUser(
	const sdl::V1_0::imtauth::CGetMembershipsByUserGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetMembershipsByUserPayload response;

	if (!m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray userId;
	sdl::V1_0::imtauth::GetMembershipsByUserRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->userId){
		userId = *arguments.input->userId;
	}

	QByteArray contextUserId = ContextUserId(gqlRequest);
	if (userId.isEmpty()){
		userId = contextUserId;
	}

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = contextPtr != nullptr ? contextPtr->GetUserInfo() : nullptr;
	const bool isAdmin = (userInfoPtr != nullptr) && userInfoPtr->IsAdmin();
	if (userId != contextUserId && !isAdmin){
		if (!m_tenantManagerCompPtr.IsValid() || !CanViewUserMemberships(
					*m_tenantManagerCompPtr.GetPtr(),
					*m_membershipManagerCompPtr.GetPtr(),
					contextUserId,
					ContextTenantId(gqlRequest),
					userId)){
			response.errorMessage = QStringLiteral("Access denied");
			return response;
		}
	}

	QByteArrayList ids = m_membershipManagerCompPtr->GetMembershipsByUser(userId);
	response.membershipIds.Emplace();
	for (const auto& id : ids){
		response.membershipIds->push_back(id);
	}

	return response;
}


sdl::V1_0::imtauth::CGetMembershipPayload CTenantMembershipManagerControllerComp::OnGetMembership(
	const sdl::V1_0::imtauth::CGetMembershipGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetMembershipPayload response;

	if (!m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray membershipId;
	sdl::V1_0::imtauth::GetMembershipRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->membershipId){
		membershipId = *arguments.input->membershipId;
	}

	imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);

	if (!membershipPtr.IsValid()){
		response.errorMessage = QStringLiteral("Membership not found");
		return response;
	}

	if (!CanViewMembership(gqlRequest, *membershipPtr)){
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	sdl::V1_0::imtauth::CTenantMembershipData membershipData;
	membershipData.id = membershipPtr->GetMembershipId();
	membershipData.userId = membershipPtr->GetUserId();
	membershipData.tenantId = membershipPtr->GetTenantId();

	membershipData.isActive = membershipPtr->IsActive();
	membershipData.joinedAt = membershipPtr->GetJoinedAt();
	membershipData.updatedAt = membershipPtr->GetUpdatedAt();
	membershipData.organizationPermissions.Emplace().FromList(membershipPtr->GetOrganizationPermissions());

	response.membership = membershipData;

	return response;
}


sdl::V1_0::imtauth::CFindMembershipPayload CTenantMembershipManagerControllerComp::OnFindMembership(
	const sdl::V1_0::imtauth::CFindMembershipGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CFindMembershipPayload response;

	if (!m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray userId;
	QByteArray tenantId;
	sdl::V1_0::imtauth::FindMembershipRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->userId){
		userId = *arguments.input->userId;
	}
	if (arguments.input && arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->FindMembership(userId, tenantId);

	if (!membershipPtr.IsValid()){
		response.errorMessage = QStringLiteral("Membership not found");
		return response;
	}

	if (!CanViewMembership(gqlRequest, *membershipPtr)){
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	sdl::V1_0::imtauth::CTenantMembershipData membershipData;
	membershipData.id = membershipPtr->GetMembershipId();
	membershipData.userId = membershipPtr->GetUserId();
	membershipData.tenantId = membershipPtr->GetTenantId();

	membershipData.isActive = membershipPtr->IsActive();
	membershipData.joinedAt = membershipPtr->GetJoinedAt();
	membershipData.updatedAt = membershipPtr->GetUpdatedAt();
	membershipData.organizationPermissions.Emplace().FromList(membershipPtr->GetOrganizationPermissions());

	response.membership = membershipData;

	return response;
}


sdl::V1_0::imtauth::CIsMemberPayload CTenantMembershipManagerControllerComp::OnIsMember(
	const sdl::V1_0::imtauth::CIsMemberGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CIsMemberPayload response;

	if (!m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray userId;
	QByteArray tenantId;
	sdl::V1_0::imtauth::IsMemberRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->userId){
		userId = *arguments.input->userId;
	}
	if (arguments.input && arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	if (userId != ContextUserId(gqlRequest) && !CanViewMembers(gqlRequest, tenantId)){
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	response.isMember = m_membershipManagerCompPtr->IsMember(userId, tenantId);

	return response;
}


sdl::V1_0::imtauth::CHasMinimumRolePayload CTenantMembershipManagerControllerComp::OnHasMinimumRole(
	const sdl::V1_0::imtauth::CHasMinimumRoleGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CHasMinimumRolePayload response;

	if (!m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray userId;
	QByteArray tenantId;
	sdl::V1_0::imtauth::HasMinimumRoleRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->userId){
		userId = *arguments.input->userId;
	}
	if (arguments.input && arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	if (userId != ContextUserId(gqlRequest) && !CanViewMembers(gqlRequest, tenantId)){
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	response.hasRole = m_membershipManagerCompPtr->IsMember(userId, tenantId);

	return response;
}


sdl::V1_0::imtauth::CGetTenantInvitationsPayload CTenantMembershipManagerControllerComp::OnGetTenantInvitations(
	const sdl::V1_0::imtauth::CGetTenantInvitationsGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetTenantInvitationsPayload response;
	if (!m_invitationManagerCompPtr.IsValid() || !m_membershipManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Invitation manager is not configured");
		return response;
	}

	QByteArray tenantId;
	imtauth::ITenantInvitationManager::Statuses statuses;
	sdl::V1_0::imtauth::GetTenantInvitationsRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (arguments.input && arguments.input->statuses){
		for (const auto& status : *arguments.input->statuses){
			statuses.append(static_cast<imtauth::ITenantInvitation::TenantInvitationStatus>(*status));
		}
	}

	if (!CanViewMembers(gqlRequest, tenantId)){
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	response.invitations.Emplace();
	for (const QByteArray& invitationId : m_invitationManagerCompPtr->GetInvitationsByTenant(tenantId, statuses)){
		imtauth::ITenantInvitationUniquePtr invitationPtr = m_invitationManagerCompPtr->GetInvitation(invitationId);
		if (invitationPtr.IsValid()){
			sdl::V1_0::imtauth::CTenantInvitationData data = ToTenantInvitationData(*invitationPtr, m_invitationManagerCompPtr->GetEffectiveStatus(*invitationPtr));
			if (m_tenantManagerCompPtr.IsValid()){
				imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(invitationPtr->GetTenantId());
				if (tenantPtr.IsValid()){
					data.tenantName = tenantPtr->GetTenantName();
				}
			}
			response.invitations->push_back(data);
		}
	}

	return response;
}


sdl::V1_0::imtauth::CGetMyTenantInvitationsPayload CTenantMembershipManagerControllerComp::OnGetMyTenantInvitations(
	const sdl::V1_0::imtauth::CGetMyTenantInvitationsGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetMyTenantInvitationsPayload response;
	if (!m_invitationManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Invitation manager is not configured");
		return response;
	}

	imtauth::ITenantInvitationManager::Statuses statuses;
	sdl::V1_0::imtauth::GetMyTenantInvitationsRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->statuses){
		for (const auto& status : *arguments.input->statuses){
			statuses.append(static_cast<imtauth::ITenantInvitation::TenantInvitationStatus>(*status));
		}
	}

	response.invitations.Emplace();
	for (const QByteArray& invitationId : m_invitationManagerCompPtr->GetInvitationsByUser(ContextUserId(gqlRequest), statuses)){
		imtauth::ITenantInvitationUniquePtr invitationPtr = m_invitationManagerCompPtr->GetInvitation(invitationId);
		if (invitationPtr.IsValid()){
			sdl::V1_0::imtauth::CTenantInvitationData data = ToTenantInvitationData(*invitationPtr, m_invitationManagerCompPtr->GetEffectiveStatus(*invitationPtr));
			if (m_tenantManagerCompPtr.IsValid()){
				imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(invitationPtr->GetTenantId());
				if (tenantPtr.IsValid()){
					data.tenantName = tenantPtr->GetTenantName();
				}
			}
			response.invitations->push_back(data);
		}
	}

	return response;
}


sdl::V1_0::imtauth::CGetOrganizationPermissionsPayload CTenantMembershipManagerControllerComp::OnGetOrganizationPermissions(
			const sdl::V1_0::imtauth::CGetOrganizationPermissionsGqlRequest& request,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetOrganizationPermissionsPayload response;

	if (!m_organizationsProviderCompPtr.IsValid()){
		return response;
	}

	sdl::V1_0::imtauth::GetOrganizationPermissionsRequestArguments arguments = request.GetRequestedArguments();
	const QByteArray userId = arguments.input && arguments.input->userId ? *arguments.input->userId : QByteArray();
	const QByteArray tenantId = arguments.input && arguments.input->tenantId ? *arguments.input->tenantId : QByteArray();
	const bool isMemberRequested = !userId.isEmpty() && !tenantId.isEmpty() && m_membershipManagerCompPtr.IsValid();

	// A refused request gets nothing, not even the permission tree
	if (isMemberRequested && userId != ContextUserId(gqlRequest) && !CanViewOrganizationData(gqlRequest, tenantId, s_viewOrganizationPermissionsPermission)){
		response.errorMessage = QStringLiteral("Access denied");

		return response;
	}

	QByteArray languageId;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		languageId = gqlContextPtr->GetLanguageId();
	}

	response.groups.Emplace();
	BuildPermissionGroupsFromProvider<sdl::V1_0::imtauth::CPermissionGroup, sdl::V1_0::imtauth::CPermissionEntry>(
			m_organizationsProviderCompPtr.GetPtr(),
			m_translationManagerCompPtr.IsValid() ? m_translationManagerCompPtr.GetPtr() : nullptr,
			*response.groups,
			languageId,
			nullptr);

	response.administratorPermissions.Emplace().FromList(GetAdministratorPermissions(*m_organizationsProviderCompPtr));

	if (isMemberRequested){
		imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->FindMembership(userId, tenantId);
		if (membershipPtr.IsValid()){
			response.memberPermissions.Emplace().FromList(membershipPtr->GetOrganizationPermissions());
		}
	}

	return response;
}


sdl::V1_0::imtauth::CAddMembershipPayload CTenantMembershipManagerControllerComp::OnAddMembership(
	const sdl::V1_0::imtauth::CAddMembershipGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CAddMembershipPayload response;

	if (!m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray userId;
	QByteArray tenantId;
	sdl::V1_0::imtauth::AddMembershipRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->userId){
		userId = *arguments.input->userId;
	}
	if (arguments.input && arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	QByteArray contextUserId = ContextUserId(gqlRequest);
	if (!m_tenantManagerCompPtr.IsValid() || !HasTenantAccess(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, ContextTenantId(gqlRequest), tenantId)){
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	if (!CanManageMembers(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, tenantId)){
		response.errorMessage = QStringLiteral("Insufficient organization permissions to add members");
		return response;
	}

	QByteArray membershipId = m_membershipManagerCompPtr->AddMembership(userId, tenantId);

	if (membershipId.isEmpty()){
		response.errorMessage = QStringLiteral("Failed to add membership");
		return response;
	}

	response.membershipId = membershipId;
	WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_memberAdded, userId);

	return response;
}


sdl::V1_0::imtauth::CRemoveMembershipPayload CTenantMembershipManagerControllerComp::OnRemoveMembership(
	const sdl::V1_0::imtauth::CRemoveMembershipGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CRemoveMembershipPayload response;

	if (!m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray membershipId;
	sdl::V1_0::imtauth::RemoveMembershipRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input && arguments.input->membershipId){
		membershipId = *arguments.input->membershipId;
	}

	// Resolve tenant from membership for permission check
	imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
	if (!membershipPtr.IsValid()){
		response.success = false;
		response.errorMessage = QStringLiteral("Membership not found");
		return response;
	}

	if (m_tenantManagerCompPtr.IsValid()){
		QByteArray tenantId = membershipPtr->GetTenantId();
		QByteArray contextUserId = ContextUserId(gqlRequest);
		if (!HasTenantAccess(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, ContextTenantId(gqlRequest), tenantId)){
			response.success = false;
			response.errorMessage = QStringLiteral("Access denied");
			return response;
		}
		bool isSelfRemoval = (membershipPtr->GetUserId() == contextUserId);
		if (!isSelfRemoval && !CanManageMembers(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, tenantId)){
			response.success = false;
			response.errorMessage = QStringLiteral("Insufficient organization permissions to remove other members");
			return response;
		}
		// A guard does not pass on a failed read: the organization might be the member's own
		imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
		if (!tenantPtr.IsValid()){
			response.success = false;
			response.errorMessage = QStringLiteral("The organization could not be read. Try again.");
			return response;
		}
		if (tenantPtr->GetOwnerId() == membershipPtr->GetUserId()){
			response.success = false;
			response.errorMessage = QStringLiteral("The owner cannot leave or be excluded from the organization. Transfer the ownership first.");
			return response;
		}
	}

	// The invitations go first: after the membership is gone a failed revocation could not be repeated.
	// The invitations revoked are written also if another one fails: they stay revoked.
	if (m_invitationManagerCompPtr.IsValid()){
		QByteArrayList revokedUserIds;
		const bool areInvitationsRevoked = m_invitationManagerCompPtr->RevokeInvitationsSentBy(membershipPtr->GetTenantId(), membershipPtr->GetUserId(), ContextUserId(gqlRequest), &revokedUserIds);
		for (const QByteArray& revokedUserId : revokedUserIds){
			WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, membershipPtr->GetTenantId(), imtauth::ApplicationAuditEvents::s_invitationRevoked, revokedUserId);
		}

		if (!areInvitationsRevoked){
			response.success = false;
			response.errorMessage = QStringLiteral("The invitations the member sent could not be revoked. Try again.");
			return response;
		}
	}

	bool success = m_membershipManagerCompPtr->RemoveMembership(membershipId);

	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to remove membership");
	}
	else{
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, membershipPtr->GetTenantId(), imtauth::ApplicationAuditEvents::s_memberRemoved, membershipPtr->GetUserId());
	}

	return response;
}


sdl::V1_0::imtauth::CCreateTenantInvitationPayload CTenantMembershipManagerControllerComp::OnCreateTenantInvitation(
	const sdl::V1_0::imtauth::CCreateTenantInvitationGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCreateTenantInvitationPayload response;
	if (!m_invitationManagerCompPtr.IsValid() || !m_membershipManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Invitation manager is not configured");
		return response;
	}

	QByteArray userId;
	QByteArray tenantId;
	sdl::V1_0::imtauth::CreateTenantInvitationRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->userId){
		userId = *arguments.input->userId;
	}
	if (arguments.input && arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}

	QByteArray contextUserId = ContextUserId(gqlRequest);
	if (!m_tenantManagerCompPtr.IsValid() || !HasTenantAccess(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, ContextTenantId(gqlRequest), tenantId)){
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	if (!CanManageMembers(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, tenantId)){
		response.errorMessage = QStringLiteral("Insufficient organization permissions to invite members");
		return response;
	}

	QByteArray invitationId = m_invitationManagerCompPtr->CreateInvitation(contextUserId, userId, tenantId);
	if (invitationId.isEmpty()){
		response.errorMessage = QStringLiteral("Failed to create tenant invitation");
		return response;
	}

	response.invitationId = invitationId;
	WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_invitationCreated, userId);

	return response;
}


sdl::V1_0::imtauth::CAcceptTenantInvitationPayload CTenantMembershipManagerControllerComp::OnAcceptTenantInvitation(
	const sdl::V1_0::imtauth::CAcceptTenantInvitationGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CAcceptTenantInvitationPayload response;
	response.success = false;

	if (!m_invitationManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("Invitation manager is not configured");
		return response;
	}

	QByteArray invitationId;
	sdl::V1_0::imtauth::AcceptTenantInvitationRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->invitationId){
		invitationId = *arguments.input->invitationId;
	}
	if (!imtbase::isValidUuid(invitationId)){
		response.errorMessage = QStringLiteral("Invalid invitation ID format");
		return response;
	}

	QByteArray membershipId = m_invitationManagerCompPtr->AcceptInvitation(invitationId, ContextUserId(gqlRequest));
	if (membershipId.isEmpty()){
		response.errorMessage = QStringLiteral("Failed to accept tenant invitation");
		return response;
	}

	response.membershipId = membershipId;
	response.success = true;

	if (m_auditLogCompPtr.IsValid()){
		imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
		if (membershipPtr.IsValid()){
			WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, membershipPtr->GetTenantId(), imtauth::ApplicationAuditEvents::s_invitationAccepted, membershipPtr->GetUserId());
		}
	}

	return response;
}


sdl::V1_0::imtauth::CRejectTenantInvitationPayload CTenantMembershipManagerControllerComp::OnRejectTenantInvitation(
	const sdl::V1_0::imtauth::CRejectTenantInvitationGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CRejectTenantInvitationPayload response;
	QByteArray invitationId;
	sdl::V1_0::imtauth::RejectTenantInvitationRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->invitationId){
		invitationId = *arguments.input->invitationId;
	}
	if (!imtbase::isValidUuid(invitationId)){
		response.errorMessage = QStringLiteral("Invalid invitation ID format");
		return response;
	}

	// The organization of the invitation is read before: a rejected invitation may no longer be found
	imtauth::ITenantInvitationUniquePtr invitationPtr;
	if (m_auditLogCompPtr.IsValid() && m_invitationManagerCompPtr.IsValid()){
		invitationPtr = m_invitationManagerCompPtr->GetInvitation(invitationId);
	}

	bool success = m_invitationManagerCompPtr.IsValid() && m_invitationManagerCompPtr->RejectInvitation(invitationId, ContextUserId(gqlRequest));
	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to reject tenant invitation");
	}
	else if (invitationPtr.IsValid()){
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, invitationPtr->GetTenantId(), imtauth::ApplicationAuditEvents::s_invitationRejected, invitationPtr->GetUserId());
	}

	return response;
}


sdl::V1_0::imtauth::CRevokeTenantInvitationPayload CTenantMembershipManagerControllerComp::OnRevokeTenantInvitation(
	const sdl::V1_0::imtauth::CRevokeTenantInvitationGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CRevokeTenantInvitationPayload response;
	if (!m_invitationManagerCompPtr.IsValid() || !m_membershipManagerCompPtr.IsValid()){
		response.success = false;
		response.errorMessage = QStringLiteral("Invitation manager is not configured");
		return response;
	}

	QByteArray invitationId;
	sdl::V1_0::imtauth::RevokeTenantInvitationRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->invitationId){
		invitationId = *arguments.input->invitationId;
	}
	if (!imtbase::isValidUuid(invitationId)){
		response.success = false;
		response.errorMessage = QStringLiteral("Invalid invitation ID format");
		return response;
	}

	imtauth::ITenantInvitationUniquePtr invitationPtr = m_invitationManagerCompPtr->GetInvitation(invitationId);
	QByteArray contextUserId = ContextUserId(gqlRequest);
	if (!invitationPtr.IsValid() || !m_tenantManagerCompPtr.IsValid() || !HasTenantAccess(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, ContextTenantId(gqlRequest), invitationPtr->GetTenantId())){
		response.success = false;
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	if (m_tenantManagerCompPtr.IsValid() && !CanManageMembers(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, invitationPtr->GetTenantId())){
		response.success = false;
		response.errorMessage = QStringLiteral("Insufficient organization permissions to revoke invitations");
		return response;
	}

	bool success = m_invitationManagerCompPtr->RevokeInvitation(invitationId, contextUserId);
	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to revoke tenant invitation");
	}
	else{
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, invitationPtr->GetTenantId(), imtauth::ApplicationAuditEvents::s_invitationRevoked, invitationPtr->GetUserId());
	}

	return response;
}


sdl::V1_0::imtauth::CResendTenantInvitationPayload CTenantMembershipManagerControllerComp::OnResendTenantInvitation(
	const sdl::V1_0::imtauth::CResendTenantInvitationGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CResendTenantInvitationPayload response;
	if (!m_invitationManagerCompPtr.IsValid() || !m_membershipManagerCompPtr.IsValid()){
		response.success = false;
		response.errorMessage = QStringLiteral("Invitation manager is not configured");
		return response;
	}

	QByteArray invitationId;
	sdl::V1_0::imtauth::ResendTenantInvitationRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->invitationId){
		invitationId = *arguments.input->invitationId;
	}
	if (!imtbase::isValidUuid(invitationId)){
		response.success = false;
		response.errorMessage = QStringLiteral("Invalid invitation ID format");
		return response;
	}

	imtauth::ITenantInvitationUniquePtr invitationPtr = m_invitationManagerCompPtr->GetInvitation(invitationId);
	if (!invitationPtr.IsValid() || !m_tenantManagerCompPtr.IsValid() || !HasTenantAccess(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), ContextUserId(gqlRequest), ContextTenantId(gqlRequest), invitationPtr->GetTenantId())){
		response.success = false;
		response.errorMessage = QStringLiteral("Access denied");
		return response;
	}

	QByteArray resendContextUser = ContextUserId(gqlRequest);
	if (m_tenantManagerCompPtr.IsValid() && !CanManageMembers(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), resendContextUser, invitationPtr->GetTenantId())){
		response.success = false;
		response.errorMessage = QStringLiteral("Insufficient organization permissions to resend invitations");
		return response;
	}

	bool success = m_invitationManagerCompPtr->ResendInvitation(invitationId);
	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to resend tenant invitation");
	}
	else{
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, invitationPtr->GetTenantId(), imtauth::ApplicationAuditEvents::s_invitationResent, invitationPtr->GetUserId());
	}

	return response;
}


sdl::V1_0::imtauth::CUpdateMembershipPermissionsPayload CTenantMembershipManagerControllerComp::OnUpdateMembershipPermissions(
	const sdl::V1_0::imtauth::CUpdateMembershipPermissionsGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CUpdateMembershipPermissionsPayload response;

	if (!m_membershipManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray membershipId;
	sdl::V1_0::imtauth::UpdateMembershipPermissionsRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->membershipId){
		membershipId = *arguments.input->membershipId;
	}

	QByteArrayList permissions;
	if (arguments.input && arguments.input->permissions){
		permissions = arguments.input->permissions->ToList();
	}

	if (m_organizationsProviderCompPtr.IsValid()){
		const QSet<QByteArray> knownPaths = GetOrganizationPermissionPaths(*m_organizationsProviderCompPtr);
		for (const QByteArray& permission : permissions){
			if (!knownPaths.contains(permission)){
				response.success = false;
				response.errorMessage = QStringLiteral("Unknown organization permission '%1'").arg(QString::fromUtf8(permission));
				return response;
			}
		}
	}

	// Resolve tenant for access check
	imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
	if (membershipPtr.IsValid()){
		QByteArray tenantId = membershipPtr->GetTenantId();

		QByteArray contextUserId = ContextUserId(gqlRequest);
		if (m_tenantManagerCompPtr.IsValid() && !HasTenantAccess(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), contextUserId, ContextTenantId(gqlRequest), tenantId)){
			response.success = false;
			response.errorMessage = QStringLiteral("Access denied");
			return response;
		}

		// The owner and the creator give any permission; a member needs the change of the permissions and gives only the ones it holds
		imtauth::ITenantInfoUniquePtr tPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
		bool isHighPriv = tPtr.IsValid() && (tPtr->GetOwnerId() == contextUserId || tPtr->GetCreatorId() == contextUserId);
		if (!isHighPriv){
			imtauth::ITenantMembershipUniquePtr actorMs = m_membershipManagerCompPtr->FindMembership(contextUserId, tenantId);
			if (actorMs.IsValid() && actorMs->IsActive()){
				const QByteArrayList actorPermissions = actorMs->GetOrganizationPermissions();
				if (!HasAnyOrganizationPermission(actorPermissions, {s_changeOrganizationPermissionsPermission})){
					response.success = false;
					response.errorMessage = QStringLiteral("Insufficient organization permissions to update member organization permissions");
					return response;
				}

				const QByteArray beyondPermission = FindPermissionBeyondActor(actorPermissions, membershipPtr->GetOrganizationPermissions(), permissions);
				if (!beyondPermission.isEmpty()){
					response.success = false;
					response.errorMessage = QStringLiteral("The organization permission '%1' cannot be given without holding it").arg(QString::fromUtf8(beyondPermission));
					return response;
				}
			} else {
				response.success = false;
				response.errorMessage = QStringLiteral("Access denied");
				return response;
			}
		}
	}

	const bool changed = membershipPtr.IsValid() && membershipPtr->HasDifferentOrganizationPermissions(permissions);
	bool success = m_membershipManagerCompPtr->UpdateMembershipOrganizationPermissions(membershipId, permissions);

	response.success = success;
	if (!success){
		response.errorMessage = QStringLiteral("Failed to update membership organization permissions");
	}
	else if (changed){
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, membershipPtr->GetTenantId(), imtauth::ApplicationAuditEvents::s_memberPermissionsChanged, membershipPtr->GetUserId(),
					QString::fromUtf8(permissions.join(", ")));
	}

	return response;
}


sdl::V1_0::imtauth::CTransferTenantOwnershipPayload CTenantMembershipManagerControllerComp::OnTransferTenantOwnership(
	const sdl::V1_0::imtauth::CTransferTenantOwnershipGqlRequest& request,
	const ::imtgql::CGqlRequest& gqlRequest,
	QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CTransferTenantOwnershipPayload response;

	if (!m_membershipManagerCompPtr.IsValid() || !m_tenantManagerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'MembershipManager' or 'TenantManager' was not set", "CTenantMembershipManagerControllerComp");
		return response;
	}

	QByteArray contextUserId = ContextUserId(gqlRequest);

	QByteArray tenantId;
	QByteArray newOwnerId;
	sdl::V1_0::imtauth::TransferTenantOwnershipRequestArguments arguments = request.GetRequestedArguments();
	if (arguments.input && arguments.input->tenantId){
		tenantId = *arguments.input->tenantId;
	}
	if (arguments.input && arguments.input->newOwnerId){
		newOwnerId = *arguments.input->newOwnerId;
	}

	if (tenantId.isEmpty() || newOwnerId.isEmpty()){
		response.success = false;
		response.errorMessage = QStringLiteral("Missing tenantId or newOwnerId");
		return response;
	}

	// Only the current owner can transfer ownership
	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!tenantPtr.IsValid()){
		response.success = false;
		response.errorMessage = QStringLiteral("Organization not found");
		return response;
	}

	QByteArray currentOwnerId = tenantPtr->GetOwnerId();
	if (currentOwnerId != contextUserId){
		response.success = false;
		response.errorMessage = QStringLiteral("Only the current owner can transfer ownership");
		return response;
	}

	// Prevent transfer to self
	if (newOwnerId == contextUserId){
		response.success = false;
		response.errorMessage = QStringLiteral("Cannot transfer ownership to yourself");
		return response;
	}

	// Verify the new owner is a member of the tenant
	if (!m_membershipManagerCompPtr->IsMember(newOwnerId, tenantId)){
		response.success = false;
		response.errorMessage = QStringLiteral("New owner must be a member of the tenant");
		return response;
	}

	// Update tenant's ownerId — ownership is tracked via ITenantInfo::GetOwnerId(), not via membership role
	bool tenantUpdated = m_tenantManagerCompPtr->UpdateTenant(tenantId, tenantPtr->GetTenantName(), tenantPtr->GetTenantDescription(), newOwnerId, true);
	if (!tenantUpdated){
		response.success = false;
		response.errorMessage = QStringLiteral("Failed to update tenant owner");
		return response;
	}

	response.success = true;
	WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_ownershipTransferred, newOwnerId);

	return response;
}


sdl::V1_0::imtauth::CGetOrganizationMembersPayload CTenantMembershipManagerControllerComp::OnGetOrganizationMembers(
			const sdl::V1_0::imtauth::CGetOrganizationMembersGqlRequest& request,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CGetOrganizationMembersPayload response;

	const sdl::V1_0::imtauth::GetOrganizationMembersRequestArguments arguments = request.GetRequestedArguments();
	const sdl::V1_0::imtauth::CGetOrganizationMembersInput input = arguments.input ? *arguments.input : sdl::V1_0::imtauth::CGetOrganizationMembersInput();

	imtauth::OrganizationMemberListRequest listRequest;
	listRequest.tenantId = input.tenantId.value_or(QByteArray());
	listRequest.text = input.text.value_or(QString());
	listRequest.isMembersOnly = input.membersOnly.value_or(false);
	listRequest.userIds = imtsdl::FromElementList(input.userIds);
	listRequest.offset = qMax(0, input.offset.value_or(0));
	listRequest.count = input.count.has_value() ? qBound(0, *input.count, s_maxMemberPageSize) : s_maxMemberPageSize;
	if (listRequest.userIds.size() > s_maxMemberPageSize){
		response.errorMessage = QStringLiteral("Too many users");

		return response;
	}

	if (listRequest.tenantId.isEmpty() || !CanViewMembers(gqlRequest, listRequest.tenantId)){
		response.errorMessage = QStringLiteral("Access denied");

		return response;
	}

	imtauth::OrganizationMemberPage page;
	const bool isRead = m_memberProviderCompPtr.IsValid()
				? m_memberProviderCompPtr->ListOrganizationMembers(listRequest, page)
				: CollectOrganizationMembers(listRequest, page);
	if (!isRead){
		response.errorMessage = QStringLiteral("The members could not be read");

		return response;
	}

	// The permissions of the members are given to whom may view them
	const bool canViewPermissions = CanViewOrganizationData(gqlRequest, listRequest.tenantId, s_viewOrganizationPermissionsPermission);

	response.totalCount = page.totalCount;
	response.rows.Emplace();
	for (const imtauth::OrganizationMemberRow& row : std::as_const(page.rows)){
		sdl::V1_0::imtauth::COrganizationMemberRow rowData;
		rowData.userId = row.userId;
		rowData.userName = row.userName;
		if (row.kind == imtauth::OrganizationMemberRow::K_INVITATION){
			rowData.kind = QStringLiteral("Invitation");
			rowData.invitationId = row.invitationId;
			rowData.invitedByUserId = row.invitedByUserId;
			rowData.invitedByName = row.invitedByName;
			rowData.createdAt = row.createdAt;
			rowData.expiresAt = row.expiresAt;
		}
		else if (row.kind == imtauth::OrganizationMemberRow::K_EXTERNAL){
			rowData.kind = QStringLiteral("External");
		}
		else{
			rowData.kind = QStringLiteral("Member");
			if (canViewPermissions){
				rowData.organizationPermissions.Emplace().FromList(row.organizationPermissions);
			}
		}

		response.rows->push_back(rowData);
	}

	return response;
}


// private methods

bool CTenantMembershipManagerControllerComp::CanViewOrganizationData(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArray& permission) const
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = contextPtr != nullptr ? contextPtr->GetUserInfo() : nullptr;
	if (userInfoPtr != nullptr && userInfoPtr->IsAdmin()){
		return true;
	}

	if (!m_tenantManagerCompPtr.IsValid() || !m_membershipManagerCompPtr.IsValid()){
		return false;
	}

	const QByteArray userId = ContextUserId(gqlRequest);

	return imtauth::HasDelegatedTenantAccess(
				*m_tenantManagerCompPtr.GetPtr(),
				*m_membershipManagerCompPtr.GetPtr(),
				m_delegatedAccessCompPtr.IsValid() ? m_delegatedAccessCompPtr.GetPtr() : nullptr,
				userId,
				tenantId, imtgql::GetRequestProductId(gqlRequest))
				&& HoldsOrganizationPermission(*m_tenantManagerCompPtr.GetPtr(), *m_membershipManagerCompPtr.GetPtr(), userId, tenantId, permission);
}


bool CTenantMembershipManagerControllerComp::CanViewMembers(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& tenantId) const
{
	return CanViewOrganizationData(gqlRequest, tenantId, s_viewOrganizationMembersPermission);
}


bool CTenantMembershipManagerControllerComp::CanViewMembership(const ::imtgql::CGqlRequest& gqlRequest, const imtauth::ITenantMembership& membership) const
{
	return membership.GetUserId() == ContextUserId(gqlRequest) || CanViewMembers(gqlRequest, membership.GetTenantId());
}


bool CTenantMembershipManagerControllerComp::CollectOrganizationMembers(
			const imtauth::OrganizationMemberListRequest& request,
			imtauth::OrganizationMemberPage& page) const
{
	page = imtauth::OrganizationMemberPage();

	if (!m_tenantManagerCompPtr.IsValid() || !m_membershipManagerCompPtr.IsValid() || !m_invitationManagerCompPtr.IsValid()){
		return false;
	}

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(request.tenantId);
	if (!tenantPtr.IsValid()){
		return true;
	}

	const QByteArray ownerId = tenantPtr->GetOwnerId();
	const QByteArray creatorId = tenantPtr->GetCreatorId();
	auto nameOf = [this](const QByteArray& userId){
		const QString name = m_userCollectionCompPtr.IsValid() ? imtauth::GetUserName(*m_userCollectionCompPtr, userId) : QString();

		return name.isEmpty() ? QString::fromUtf8(userId) : name;
	};

	// The owner, the creator and the members are in the organization: an invitation of one of them is stale
	QSet<QByteArray> insiderIds;
	insiderIds.insert(ownerId);
	insiderIds.insert(creatorId);

	QList<imtauth::OrganizationMemberRow> members;
	bool isOwnerFound = false;
	for (const QByteArray& membershipId : m_membershipManagerCompPtr->GetMembershipsByTenant(request.tenantId)){
		imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
		if (!membershipPtr.IsValid() || !membershipPtr->IsActive()){
			continue;
		}

		const QByteArray userId = membershipPtr->GetUserId();
		insiderIds.insert(userId);

		// The creator is no member unless it owns the organization
		if (!creatorId.isEmpty() && userId == creatorId && userId != ownerId){
			continue;
		}

		imtauth::OrganizationMemberRow row;
		row.userId = userId;
		row.userName = nameOf(userId);
		row.organizationPermissions = membershipPtr->GetOrganizationPermissions();
		members.append(row);
		isOwnerFound = isOwnerFound || userId == ownerId;
	}

	if (!ownerId.isEmpty() && !isOwnerFound){
		imtauth::OrganizationMemberRow row;
		row.userId = ownerId;
		row.userName = nameOf(ownerId);
		members.append(row);
	}

	QList<imtauth::OrganizationMemberRow> invitations;
	const imtauth::ITenantInvitationManager::Statuses statuses = {imtauth::ITenantInvitation::TIS_PENDING};
	const QByteArrayList invitationIds = request.isMembersOnly
				? QByteArrayList()
				: m_invitationManagerCompPtr->GetInvitationsByTenant(request.tenantId, statuses);
	for (const QByteArray& invitationId : invitationIds){
		imtauth::ITenantInvitationUniquePtr invitationPtr = m_invitationManagerCompPtr->GetInvitation(invitationId);
		if (!invitationPtr.IsValid() || insiderIds.contains(invitationPtr->GetUserId())){
			continue;
		}

		imtauth::OrganizationMemberRow row;
		row.kind = imtauth::OrganizationMemberRow::K_INVITATION;
		row.userId = invitationPtr->GetUserId();
		row.userName = nameOf(row.userId);
		row.invitationId = invitationPtr->GetInvitationId();
		row.invitedByUserId = invitationPtr->GetInvitedByUserId();
		row.invitedByName = nameOf(row.invitedByUserId);
		row.createdAt = invitationPtr->GetCreatedAt();
		row.expiresAt = invitationPtr->GetExpiresAt();
		invitations.append(row);
	}

	// The users the organization created, neither in it nor invited
	QList<imtauth::OrganizationMemberRow> externals;
	if (!request.isMembersOnly && m_bindingManagerCompPtr.IsValid()){
		QSet<QByteArray> invitedIds;
		for (const imtauth::OrganizationMemberRow& invitation : std::as_const(invitations)){
			invitedIds.insert(invitation.userId);
		}

		for (const QByteArray& userId : m_bindingManagerCompPtr->GetEntityIds(request.tenantId, *m_creatorBindingEntityTypeAttrPtr)){
			if (insiderIds.contains(userId) || invitedIds.contains(userId)
						|| (m_userCollectionCompPtr.IsValid() && !m_userCollectionCompPtr->GetElementInfo(userId, imtbase::ICollectionInfo::EIT_NAME).isValid())){
				continue;
			}

			imtauth::OrganizationMemberRow row;
			row.kind = imtauth::OrganizationMemberRow::K_EXTERNAL;
			row.userId = userId;
			row.userName = nameOf(userId);
			externals.append(row);
		}
	}

	// The invitations first, then the members, then the external users, by name as the database sorts them
	auto isBefore = [](const imtauth::OrganizationMemberRow& left, const imtauth::OrganizationMemberRow& right){
		return left.userName != right.userName ? left.userName < right.userName : left.userId < right.userId;
	};
	std::sort(invitations.begin(), invitations.end(), isBefore);
	std::sort(members.begin(), members.end(), isBefore);
	std::sort(externals.begin(), externals.end(), isBefore);

	const QString text = request.text.trimmed();
	QList<imtauth::OrganizationMemberRow> rows;
	for (const imtauth::OrganizationMemberRow& row : invitations + members + externals){
		if ((text.isEmpty() || row.userName.contains(text, Qt::CaseInsensitive)) && (request.userIds.isEmpty() || request.userIds.contains(row.userId))){
			rows.append(row);
		}
	}

	page.totalCount = rows.size();
	page.rows = rows.mid(qMax(0, request.offset), request.count);

	return true;
}


} // namespace imtauthgql
