// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CTenantCollectionDocumentServiceComp.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/TenantCollectionDocumentService.h>


// Qt includes
#include <QMap>
#include <QSet>

// ACF includes
#include <idoc/IUndoManager.h>

// ImtCore includes
#include <imtbase/COperationContext.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/ITenantInfo.h>
#include <imtauth/IUserManager.h>
#include <imtgql/IGqlContext.h>
#include <imtdoc/CDocumentSavedEvent.h>
#include <imtdoc/imtdoc.h>
#include <imtauth/imtauth.h>
#include <imtauth/AuditLog.h>
#include <imtauthgql/AuditLogAccess.h>
#include <imtauthgql/TenantAccess.h>
#include <imtservergql/imtservergql.h>


namespace
{


	QString TenantInvitationStatusToString(imtauth::ITenantInvitation::TenantInvitationStatus status)
{
	switch (status){
		case imtauth::ITenantInvitation::TIS_ACCEPTED:
			return QStringLiteral("Accepted");
		case imtauth::ITenantInvitation::TIS_REJECTED:
			return QStringLiteral("Rejected");
		case imtauth::ITenantInvitation::TIS_REVOKED:
			return QStringLiteral("Revoked");
		case imtauth::ITenantInvitation::TIS_EXPIRED:
			return QStringLiteral("Expired");
		case imtauth::ITenantInvitation::TIS_PENDING:
		default:
			return QStringLiteral("Pending");
	}
}


// An unsaved organization is edited anywhere (inside one it becomes a sub-organization), a stored one only from inside it.
bool IsOrganizationContextValid(
			const imtdoc::IDocumentService& documentService,
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			const QByteArray& contextTenantId)
{
	QByteArray storedTenantId;
	const imtdoc::IDocumentService::DocumentList documentList = documentService.GetOpenedDocumentList(workspaceId);
	for (const imtdoc::IDocumentService::DocumentListItem& documentItem : documentList){
		if (documentItem.documentId == documentId){
			storedTenantId = imtdoc::SourceRefToObjectId(documentItem.documentSourceRef);
			break;
		}
	}

	return storedTenantId.isEmpty() || storedTenantId == contextTenantId;
}


} // anonymous namespace


namespace imtauthgql
{


// protected methods

// reimplemented (CTenantCollectionDocumentServiceGqlHandlerCompBase)

sdl::V1_0::imtauth::CTenantData CTenantCollectionDocumentServiceComp::OnGetTenantRepresentation(
			const sdl::V1_0::imtauth::CGetTenantRepresentationGqlRequest& getTenantRepresentationRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::GetTenantRepresentationRequestArguments arguments = getTenantRepresentationRequest.GetRequestedArguments();

	QByteArray objectId;
	if (arguments.input->id){
		objectId = *arguments.input->id;
	}

	istd::IChangeableSharedPtr documentPtr = GetReadableTenantDocument(objectId, gqlRequest, errorMessage);
	imtauth::ITenantInfo* tenantPtr = dynamic_cast<imtauth::ITenantInfo*>(documentPtr.GetPtr());
	if (tenantPtr == nullptr){
		return sdl::V1_0::imtauth::CTenantData();
	}

	QByteArray userObjectId;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	QByteArray contextTenantId;
	if (gqlContextPtr != nullptr){
		contextTenantId = gqlContextPtr->GetTenantId();
		userObjectId = gqlContextPtr->GetUserId();
	}

	sdl::V1_0::imtauth::CTenantData response;
	QByteArray tenantId = tenantPtr->GetTenantId();

	response.id = tenantId;

	bool isSystemAdmin = false;
	if (gqlContextPtr != nullptr){
		const imtauth::IUserInfo* contextUserInfoPtr = gqlContextPtr->GetUserInfo();
		if (contextUserInfoPtr != nullptr){
			isSystemAdmin = contextUserInfoPtr->IsAdmin();
		}
	}

	const bool isCreator = (!tenantId.isEmpty() && tenantPtr->GetCreatorId() == userObjectId);
	const bool isOwner = (!tenantId.isEmpty() && tenantPtr->GetOwnerId() == userObjectId);

	response.name = tenantPtr->GetTenantName();
	response.description = tenantPtr->GetTenantDescription();
	response.ownerId = tenantPtr->GetOwnerId();
	response.creatorId = tenantPtr->GetCreatorId();
	if (m_userCollectionCompPtr.IsValid()){
		response.ownerName = imtauth::GetUserName(*m_userCollectionCompPtr, tenantPtr->GetOwnerId());
		response.creatorName = imtauth::GetUserName(*m_userCollectionCompPtr, tenantPtr->GetCreatorId());
	}
	response.isActive = tenantPtr->IsActive();
	response.createdAt = tenantPtr->GetCreatedAt();
	response.updatedAt = tenantPtr->GetUpdatedAt();

	// Pass current user ID so GUI can determine role-based access
	if (gqlContextPtr != nullptr){
		response.currentUserId = gqlContextPtr->GetUserId();
	}

	// Populate the organization permissions available to the *current user* within this tenant
	// (used by TenantEditor to know what org features the user can manage)
	QByteArrayList currentUserOrganizationPermissions;
	if (m_membershipManagerCompPtr.IsValid() && gqlContextPtr != nullptr){
		QByteArray currentUid = gqlContextPtr->GetUserId();
		if (!currentUid.isEmpty()){
			imtauth::ITenantMembershipUniquePtr myMs = m_membershipManagerCompPtr->FindMembership(currentUid, tenantId);
			if (myMs.IsValid()){
				currentUserOrganizationPermissions = myMs->GetOrganizationPermissions();
				response.currentUserOrganizationPermissions.Emplace().FromList(currentUserOrganizationPermissions);
			}
		}
	}

	// The permissions of the members are read by whom GetOrganizationPermissions gives them
	const bool canViewMemberPermissions = isSystemAdmin || isCreator || isOwner
				|| HasAnyOrganizationPermission(currentUserOrganizationPermissions, {s_viewOrganizationPermissionsPermission});

	// Every member and invitation is read only for a client that asks for them: the editor reads them a portion at a time
	// (GetOrganizationMembers)
	const sdl::V1_0::imtauth::GetTenantRepresentationRequestInfo requestInfo = getTenantRepresentationRequest.GetRequestInfo();

	if (requestInfo.isMembersRequested && m_membershipManagerCompPtr.IsValid()){
		QByteArrayList membershipIds = m_membershipManagerCompPtr->GetMembershipsByTenant(tenantId);
		response.members.Emplace();

		QByteArray ownerId = tenantPtr->GetOwnerId();
		QByteArray creatorId = tenantPtr->GetCreatorId();

		bool ownerFound = false;

		for (const QByteArray& membershipId : membershipIds){
			imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
			if (membershipPtr.IsValid() && membershipPtr->IsActive()){
				QByteArray userId = membershipPtr->GetUserId();

				// Skip Creator (unless they are also the Owner)
				if (!creatorId.isEmpty() && userId == creatorId && userId != ownerId){
					continue;
				}

				sdl::V1_0::imtauth::CTenantMemberEntry memberEntry;
				memberEntry.id = userId;

				if (m_userCollectionCompPtr.IsValid()){
					memberEntry.name = imtauth::GetUserName(*m_userCollectionCompPtr, userId);
				}

				if (canViewMemberPermissions){
					memberEntry.organizationPermissions.Emplace().FromList(membershipPtr->GetOrganizationPermissions());
				}

				response.members->push_back(memberEntry);

				if (!ownerId.isEmpty() && userId == ownerId){
					ownerFound = true;
				}
			}
		}

		// Ensure the Owner always appears in the members list even if no membership entry exists
		if (!ownerId.isEmpty() && !ownerFound){
			sdl::V1_0::imtauth::CTenantMemberEntry ownerEntry;
			ownerEntry.id = ownerId;
			if (m_userCollectionCompPtr.IsValid()){
				ownerEntry.name = imtauth::GetUserName(*m_userCollectionCompPtr, ownerId);
			}
			response.members->push_back(ownerEntry);
		}
	}

	if (requestInfo.isPendingInvitationsRequested && m_invitationManagerCompPtr.IsValid()){
		imtauth::ITenantInvitationManager::Statuses statuses;
		statuses.append(imtauth::ITenantInvitation::TIS_PENDING);
		QByteArrayList invitationIds = m_invitationManagerCompPtr->GetInvitationsByTenant(tenantId, statuses);
		response.pendingInvitations.Emplace();

		// Collect IDs of users that are already part of the tenant so we can
		// suppress stale pending invitations for them (e.g. an invitation that
		// pre-dates the user becoming the tenant's owner/creator/member).
		QSet<QByteArray> existingMemberUserIds;
		if (!tenantPtr->GetOwnerId().isEmpty()){
			existingMemberUserIds.insert(tenantPtr->GetOwnerId());
		}
		if (!tenantPtr->GetCreatorId().isEmpty()){
			existingMemberUserIds.insert(tenantPtr->GetCreatorId());
		}
		if (m_membershipManagerCompPtr.IsValid()){
			QByteArrayList membershipIds = m_membershipManagerCompPtr->GetMembershipsByTenant(tenantId);
			for (const QByteArray& mId : membershipIds){
				imtauth::ITenantMembershipUniquePtr mPtr = m_membershipManagerCompPtr->GetMembership(mId);
				if (mPtr.IsValid() && mPtr->IsActive()){
					existingMemberUserIds.insert(mPtr->GetUserId());
				}
			}
		}
		for (const QByteArray& invitationId : invitationIds){
			imtauth::ITenantInvitationUniquePtr invitationPtr = m_invitationManagerCompPtr->GetInvitation(invitationId);
			if (invitationPtr.IsValid()){
				// Suppress invitations targeting users that are already
				// part of the tenant (owner/creator/active member).
				if (existingMemberUserIds.contains(invitationPtr->GetUserId())){
					continue;
				}
				sdl::V1_0::imtauth::CTenantInvitationEntry invitationEntry;
				invitationEntry.id = invitationPtr->GetInvitationId();
				invitationEntry.userId = invitationPtr->GetUserId();
				invitationEntry.status = TenantInvitationStatusToString(m_invitationManagerCompPtr->GetEffectiveStatus(*invitationPtr));
				invitationEntry.invitedByUserId = invitationPtr->GetInvitedByUserId();
				invitationEntry.createdAt = invitationPtr->GetCreatedAt();
				invitationEntry.expiresAt = invitationPtr->GetExpiresAt();

				if (m_userCollectionCompPtr.IsValid()){
					invitationEntry.userName = imtauth::GetUserName(*m_userCollectionCompPtr, invitationPtr->GetUserId());
					invitationEntry.invitedByName = imtauth::GetUserName(*m_userCollectionCompPtr, invitationPtr->GetInvitedByUserId());
				}

				response.pendingInvitations->push_back(invitationEntry);
			}
		}
	}

	// availableRoles will be provided by the client-side RoleCollectionDataProvider

	// Tenant-scoped permissions (selected subset of product permissions)
	response.tenantPermissions.Emplace().FromList(tenantPtr->GetTenantPermissions());

	// Hierarchy fields
	const QByteArray parentTenantId = tenantId.isEmpty() ? contextTenantId : tenantPtr->GetParentTenantId();
	response.parentTenantId = parentTenantId;
	if (!parentTenantId.isEmpty() && m_tenantManagerCompPtr.IsValid()){
		imtauth::ITenantInfoUniquePtr parentTenantPtr = m_tenantManagerCompPtr->GetTenant(parentTenantId);
		if (parentTenantPtr.IsValid()){
			response.parentTenantName = parentTenantPtr->GetTenantName();
		}
	}
	response.isSystemTenant = (tenantPtr->GetTenantId() == imtauth::GetSystemTenantId());

	// The creator, the superuser and the owner of a sub-organization edit the scope; the others read it.
	response.canEditTenantPermissions = tenantId.isEmpty()
				|| imtauth::IsTenantPermissionScopeEditor(tenantPtr->GetCreatorId(), tenantPtr->GetOwnerId(), tenantPtr->GetParentTenantId(), userObjectId, isSystemAdmin);
	if (*response.canEditTenantPermissions && !parentTenantId.isEmpty() && m_tenantManagerCompPtr.IsValid()){
		response.parentTenantPermissions.Emplace().FromList(m_tenantManagerCompPtr->GetTenantPermissions(parentTenantId));
	}

	return response;
}


sdl::V1_0::imtbase::CDocumentOperationStatus CTenantCollectionDocumentServiceComp::OnUpdateTenantFromRepresentation(
			const sdl::V1_0::imtauth::CUpdateTenantFromRepresentationGqlRequest& updateTenantFromRepresentationRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::UpdateTenantFromRepresentationRequestArguments arguments = updateTenantFromRepresentationRequest.GetRequestedArguments();
	sdl::V1_0::imtbase::CDocumentOperationStatus response;
	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;

	QByteArray documentId;
	if (arguments.input->documentId){
		documentId = *arguments.input->documentId;
	}

	if (documentId.isEmpty()){
		errorMessage = QStringLiteral("Missing document ID");
		return response;
	}

	QByteArray contextUserId;
	QByteArray contextTenantId;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		contextUserId = gqlContextPtr->GetUserId();
		contextTenantId = gqlContextPtr->GetTenantId();
	}

	QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	if (!IsOrganizationContextValid(*m_documentManagerCompPtr, workspaceId, documentId, contextTenantId)){
		errorMessage = QStringLiteral("An organization can be edited only while you work in it. Switch to the organization first.");
		return response;
	}

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr);
	if (!documentPtr.IsValid()){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	imtauth::ITenantInfo* tenantPtr = dynamic_cast<imtauth::ITenantInfo*>(documentPtr.GetPtr());
	if (tenantPtr == nullptr){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	SyncStoredData(*tenantPtr);

	sdl::V1_0::imtauth::CTenantData tenantData;
	if (arguments.input->tenant){
		tenantData = *arguments.input->tenant;
	}

	QByteArray tenantId = tenantPtr->GetTenantId();
	const bool isNewTenant = tenantId.isEmpty();

	const EditorAccess access = GetEditorAccess(*tenantPtr, gqlRequest);
	const bool isCreator = access.isCreator;
	const bool isOwner = access.isOwner;
	const bool isAdmin = access.isAdmin;
	const bool isMember = access.isMember;
	const bool canInviteOrganizationMember = access.isSystemAdmin || HasAnyOrganizationPermission(access.permissions, {s_inviteOrganizationMemberPermission});
	const bool canExcludeOrganizationMember = access.isSystemAdmin || HasAnyOrganizationPermission(access.permissions, {s_excludeOrganizationMemberPermission});

	// Block updates from non-members (e.g., invited users who haven't accepted yet)
	if (!isNewTenant && !isOwner && !isCreator && !isMember){
		return response;
	}

	// A stored organization changes its name, description and state only by SetTenantProperties
	if (isNewTenant){
		if (tenantData.name){
			tenantPtr->SetTenantName(*tenantData.name);
		}

		if (tenantData.description){
			tenantPtr->SetTenantDescription(*tenantData.description);
		}

		if (tenantData.isActive){
			tenantPtr->SetActive(*tenantData.isActive);
		}
	}

	// The creator picks the owner until the organization is saved; afterwards the ownership is transferred
	if (isNewTenant && tenantData.ownerId && !tenantData.ownerId->isEmpty() && *tenantData.ownerId != tenantPtr->GetOwnerId()){
		imtbase::IObjectCollection::DataPtr ownerDataPtr;
		if (!m_userCollectionCompPtr.IsValid() || !m_userCollectionCompPtr->GetObjectData(*tenantData.ownerId, ownerDataPtr)){
			errorMessage = QStringLiteral("Owner user not found");
			return response;
		}

		tenantPtr->SetOwnerId(*tenantData.ownerId);
	}

	// CreatorId and OwnerId are set once on first save: who edits a stored organization without them does not become either.
	// Prefer explicit ownerId from representation; otherwise fallback to context user.
	QByteArray resolvedOwnerId = tenantPtr->GetOwnerId();
	if (isNewTenant && resolvedOwnerId.isEmpty()){
		if (tenantData.ownerId && !tenantData.ownerId->isEmpty()){
			resolvedOwnerId = *tenantData.ownerId;
		}
		else if (!contextUserId.isEmpty()){
			resolvedOwnerId = contextUserId;
		}

		if (!resolvedOwnerId.isEmpty()){
			tenantPtr->SetOwnerId(resolvedOwnerId);
		}
	}

	QByteArray resolvedCreatorId = tenantPtr->GetCreatorId();
	if (isNewTenant && resolvedCreatorId.isEmpty()){
		if (!contextUserId.isEmpty()){
			resolvedCreatorId = contextUserId;
		}
		else if (!resolvedOwnerId.isEmpty()){
			resolvedCreatorId = resolvedOwnerId;
		}

		if (!resolvedCreatorId.isEmpty()){
			tenantPtr->SetCreatorId(resolvedCreatorId);
		}
	}

	if (isNewTenant && (tenantPtr->GetOwnerId().isEmpty() || tenantPtr->GetCreatorId().isEmpty())){
		errorMessage = QStringLiteral("Unable to save tenant: OwnerId and CreatorId must be set");
		return response;
	}

	if (isNewTenant){
		tenantPtr->SetParentTenantId(contextTenantId);
	}

	bool hasPermissionsChange = false;
	if (tenantData.tenantPermissions){
		const QByteArrayList newPermissions = tenantData.tenantPermissions->ToList();
		const QByteArrayList currentPermissions = tenantPtr->GetTenantPermissions();
		hasPermissionsChange = QSet<QByteArray>(newPermissions.begin(), newPermissions.end()) != QSet<QByteArray>(currentPermissions.begin(), currentPermissions.end());
		if (hasPermissionsChange){
			if (!m_tenantManagerCompPtr.IsValid()){
				errorMessage = QStringLiteral("Organization permissions cannot be changed: the tenant manager is not configured");
				return response;
			}

			if (!CheckTenantPermissionsChange(
						*m_tenantManagerCompPtr,
						tenantPtr->GetCreatorId(),
						tenantPtr->GetOwnerId(),
						tenantPtr->GetParentTenantId(),
						currentPermissions,
						newPermissions,
						contextUserId,
						access.isSystemAdmin,
						errorMessage)){
				return response;
			}

			tenantPtr->SetTenantPermissions(newPermissions);
		}
	}

	// Only Owner/Admin can manage members (add/remove/change roles)
	// Exception: any member can remove themselves (leave)
	if (!tenantId.isEmpty() && tenantData.members && m_membershipManagerCompPtr.IsValid()){
		QByteArrayList currentMembershipIds = m_membershipManagerCompPtr->GetMembershipsByTenant(tenantId);
		QMap<QByteArray, QByteArray> userIdToMembershipId;
		QSet<QByteArray> currentUserIds;
		for (const QByteArray& membershipId : currentMembershipIds){
			imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
			if (membershipPtr.IsValid() && membershipPtr->IsActive()){
				currentUserIds.insert(membershipPtr->GetUserId());
				userIdToMembershipId[membershipPtr->GetUserId()] = membershipId;
			}
		}

		QSet<QByteArray> newUserIds;
		if (tenantData.members){
			for (const sdl::V1_0::imtauth::CTenantMemberEntry& member : tenantData.members->ToList()){
				newUserIds.insert(*member.id);
			}
		}

		QSet<QByteArray> removedUserIds = currentUserIds;
		for (const QByteArray& userId : newUserIds){
			removedUserIds.remove(userId);
		}

		QSet<QByteArray> addedUserIds = newUserIds;
		for (const QByteArray& userId : currentUserIds){
			addedUserIds.remove(userId);
		}

		// Determine if current user is leaving (self-removal)
		bool isSelfLeaving = isMember && !isOwner && !isCreator && currentUserIds.contains(contextUserId) && !newUserIds.contains(contextUserId);

		bool removesOthers = false;
		for (const QByteArray& removedUserId : removedUserIds){
			if (removedUserId != contextUserId){
				removesOthers = true;
				break;
			}
		}

		if (removesOthers && !isCreator && !isOwner && !isAdmin && !canExcludeOrganizationMember){
			errorMessage = QStringLiteral("Permission denied: /OrganizationManagement/Members/Edit/Exclude");
			return response;
		}

		if (!addedUserIds.isEmpty() && !isCreator && !isOwner && !isAdmin && !canInviteOrganizationMember){
			errorMessage = QStringLiteral("Permission denied: /OrganizationManagement/Members/Edit/Invite");
			return response;
		}

		if (isOwner || isCreator || isAdmin || isNewTenant){
			// Creator/Owner/Admin can remove any member (except creator/owner) and add new ones
			QByteArray ownerId = tenantPtr->GetOwnerId();
			QByteArray creatorId = tenantPtr->GetCreatorId();
			QByteArrayList excludedUserIds;
			for (const QByteArray& existingUserId : currentUserIds){
				if (!newUserIds.contains(existingUserId) && existingUserId != ownerId && existingUserId != creatorId){
					excludedUserIds << existingUserId;
				}
			}

			// The invitations of the excluded members go first: after a membership is gone a failed revocation could not be repeated.
			// A failure stops before the document and the members change; the invitations already revoked stay revoked.
			for (const QByteArray& excludedUserId : excludedUserIds){
				if (!RevokeInvitationsSentBy(gqlRequest, tenantId, excludedUserId, contextUserId)){
					errorMessage = QStringLiteral("The invitations an excluded member sent could not be revoked. Try again.");
					return response;
				}
			}

			// Each change is written as soon as it is made: a later step that fails leaves the earlier ones in the log
			for (const QByteArray& excludedUserId : excludedUserIds){
				if (!m_membershipManagerCompPtr->RemoveMembership(userIdToMembershipId.value(excludedUserId))){
					errorMessage = QStringLiteral("A member could not be excluded. Try again.");
					return response;
				}

				WriteAuditEvent(gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_memberRemoved, excludedUserId);
			}

			for (const QByteArray& addUserId : newUserIds){
				if (!currentUserIds.contains(addUserId)){
					if (m_invitationManagerCompPtr.IsValid() && !m_invitationManagerCompPtr->CreateInvitation(contextUserId, addUserId, tenantId).isEmpty()){
						WriteAuditEvent(gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_invitationCreated, addUserId);
					}
				}
			}
		} else if (isSelfLeaving){
			// Non-admin member can only remove themselves; the own invitations go first
			if (!RevokeInvitationsSentBy(gqlRequest, tenantId, contextUserId, contextUserId)){
				errorMessage = QStringLiteral("The invitations you sent could not be revoked. Try again.");
				return response;
			}

			if (!m_membershipManagerCompPtr->RemoveMembership(userIdToMembershipId.value(contextUserId))){
				errorMessage = QStringLiteral("You could not leave the organization. Try again.");
				return response;
			}

			WriteAuditEvent(gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_memberRemoved, contextUserId);
		}
	}

	if (!CommitTenantDocument(workspaceId, documentId, *documentPtr, gqlRequest, errorMessage)){
		return response;
	}

	// A new organization has no audit log yet: its ID is given by the save
	if (!tenantId.isEmpty() && hasPermissionsChange){
		WriteAuditEvent(gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_organizationChanged, tenantId, tenantPtr->GetTenantName());
	}

	if (!tenantId.isEmpty()){
		// The stored scope is already the new one, so only the sub-organizations are narrowed here.
		// This also runs when the scope is unchanged, so retrying the save completes a cascade that failed earlier.
		if (m_tenantManagerCompPtr.IsValid() && !NarrowSubOrganizationPermissions(*m_tenantManagerCompPtr, tenantId, errorMessage)){
			return response;
		}
	}

	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Success;

	return response;
}


sdl::V1_0::imtauth::CTenantProperties CTenantCollectionDocumentServiceComp::OnGetTenantProperties(
			const sdl::V1_0::imtauth::CGetTenantPropertiesGqlRequest& getTenantPropertiesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::GetTenantPropertiesRequestArguments arguments = getTenantPropertiesRequest.GetRequestedArguments();

	QByteArray documentId;
	if (arguments.input->id){
		documentId = *arguments.input->id;
	}

	istd::IChangeableSharedPtr documentPtr = GetReadableTenantDocument(documentId, gqlRequest, errorMessage);
	const imtauth::ITenantInfo* tenantPtr = dynamic_cast<const imtauth::ITenantInfo*>(documentPtr.GetPtr());
	if (tenantPtr == nullptr){
		return sdl::V1_0::imtauth::CTenantProperties();
	}

	sdl::V1_0::imtauth::CTenantProperties response;
	response.name = tenantPtr->GetTenantName();
	response.description = tenantPtr->GetTenantDescription();
	response.isActive = tenantPtr->IsActive();

	return response;
}


sdl::V1_0::imtbase::CDocumentOperationStatus CTenantCollectionDocumentServiceComp::OnSetTenantProperties(
			const sdl::V1_0::imtauth::CSetTenantPropertiesGqlRequest& setTenantPropertiesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::SetTenantPropertiesRequestArguments arguments = setTenantPropertiesRequest.GetRequestedArguments();
	sdl::V1_0::imtbase::CDocumentOperationStatus response;
	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;

	QByteArray documentId;
	if (arguments.input->documentId){
		documentId = *arguments.input->documentId;
	}

	if (documentId.isEmpty()){
		errorMessage = QStringLiteral("Missing document ID");
		return response;
	}

	if (!arguments.input->properties){
		errorMessage = QStringLiteral("Missing organization properties");
		return response;
	}

	const sdl::V1_0::imtauth::CTenantProperties properties = *arguments.input->properties;

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray contextTenantId = gqlContextPtr != nullptr ? gqlContextPtr->GetTenantId() : QByteArray();
	const QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	if (!IsOrganizationContextValid(*m_documentManagerCompPtr, workspaceId, documentId, contextTenantId)){
		errorMessage = QStringLiteral("An organization can be edited only while you work in it. Switch to the organization first.");
		return response;
	}

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr);
	imtauth::ITenantInfo* tenantPtr = dynamic_cast<imtauth::ITenantInfo*>(documentPtr.GetPtr());
	if (tenantPtr == nullptr){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	SyncStoredData(*tenantPtr);

	// A new organization takes them with the rest of its representation and is saved as a whole
	if (tenantPtr->GetTenantId().isEmpty()){
		errorMessage = QStringLiteral("The properties of a new organization are set with the organization");
		return response;
	}

	const EditorAccess access = GetEditorAccess(*tenantPtr, gqlRequest);

	// As in UpdateTenantFromRepresentation: invited users and other non-members change nothing
	if (!access.isOwner && !access.isCreator && !access.isMember){
		errorMessage = QStringLiteral("Access denied");
		return response;
	}

	const bool hasNameChange = properties.name && (*properties.name != tenantPtr->GetTenantName());
	const bool hasDescriptionChange = properties.description && (*properties.description != tenantPtr->GetTenantDescription());
	const bool hasActiveChange = properties.isActive && (*properties.isActive != tenantPtr->IsActive());

	const bool hasFullAccess = access.isSystemAdmin || access.isCreator || access.isOwner;

	if (hasNameChange && !hasFullAccess && !HasAnyOrganizationPermission(access.permissions, {s_changeOrganizationNamePermission})){
		errorMessage = QStringLiteral("Permission denied: /OrganizationManagement/Edit/ChangeName");
		return response;
	}

	if (hasDescriptionChange && !hasFullAccess && !HasAnyOrganizationPermission(access.permissions, {s_changeOrganizationDescriptionPermission})){
		errorMessage = QStringLiteral("Permission denied: /OrganizationManagement/Edit/ChangeDescription");
		return response;
	}

	if (hasActiveChange && !hasFullAccess && !HasAnyOrganizationPermission(access.permissions, GetEditOrganizationPermissions())){
		errorMessage = QStringLiteral("Permission denied: ChangeOrganization");
		return response;
	}

	// Nothing changes: no save, no revision
	if (!hasNameChange && !hasDescriptionChange && !hasActiveChange){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Success;
		return response;
	}

	if (hasNameChange){
		tenantPtr->SetTenantName(*properties.name);
	}

	if (hasDescriptionChange){
		tenantPtr->SetTenantDescription(*properties.description);
	}

	if (hasActiveChange){
		tenantPtr->SetActive(*properties.isActive);
	}

	// The scope does not change here, so the sub-organizations are not narrowed (UpdateTenantFromRepresentation does it)
	if (!CommitTenantDocument(workspaceId, documentId, *documentPtr, gqlRequest, errorMessage)){
		return response;
	}

	const QByteArray tenantId = tenantPtr->GetTenantId();
	if (hasNameChange || hasDescriptionChange){
		WriteAuditEvent(gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_organizationChanged, tenantId, tenantPtr->GetTenantName());
	}

	if (hasActiveChange){
		WriteAuditEvent(
					gqlRequest,
					tenantId,
					*properties.isActive ? imtauth::ApplicationAuditEvents::s_organizationActivated : imtauth::ApplicationAuditEvents::s_organizationDeactivated,
					tenantId,
					tenantPtr->GetTenantName());
	}

	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Success;

	return response;
}


// reimplemented (imtdoc::IDocumentServiceEventHandler)

bool CTenantCollectionDocumentServiceComp::ProcessEvent(imtdoc::CEventBase* eventPtr)
{
	imtdoc::CDocumentSavedEvent* savedEventPtr = dynamic_cast<imtdoc::CDocumentSavedEvent*>(eventPtr);
	if (savedEventPtr != nullptr){
		QByteArray documentId = savedEventPtr->GetDocumentId();
		QByteArray workspaceId = savedEventPtr->GetWorkspaceId();
		QByteArray objectId = imtdoc::SourceRefToObjectId(savedEventPtr->GetDocumentSourceRef());

		istd::IChangeableSharedPtr documentPtr;
		imtauth::ITenantInfo* documentTicketPtr = nullptr;
		if (m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr) == imtdoc::IDocumentService::OS_OK){
			documentTicketPtr = dynamic_cast<imtauth::ITenantInfo*>(documentPtr.GetPtr());
		}

		if (documentTicketPtr != nullptr){
			QByteArray tenantId = documentTicketPtr->GetTenantId();
			if (tenantId.isEmpty()){
				documentTicketPtr->SetTenantId(objectId);

				m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, *documentPtr);

				imtdoc::IDocumentService::TaskParams saveParams;
				saveParams.workspaceId = workspaceId;
				saveParams.documentId = documentId;
				QByteArray saveTaskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_SAVE, saveParams);
				m_documentManagerCompPtr->WaitForTaskFinished(saveTaskId);

				// Auto-create OWNER membership for the tenant creator
				QByteArray ownerId = documentTicketPtr->GetOwnerId();
				if (m_membershipManagerCompPtr.IsValid() && !ownerId.isEmpty()){
					m_membershipManagerCompPtr->AddMembership(ownerId, objectId);
				}
			}
		}
	}

	return true;
}


// private methods

istd::IChangeableSharedPtr CTenantCollectionDocumentServiceComp::GetReadableTenantDocument(
			const QByteArray& documentId,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (documentId.isEmpty()){
		errorMessage = QStringLiteral("Missing document ID");
		return istd::IChangeableSharedPtr();
	}

	const QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray contextTenantId = gqlContextPtr != nullptr ? gqlContextPtr->GetTenantId() : QByteArray();

	// A just created organization is still read back outside of any organization before the client switches into it.
	if (!contextTenantId.isEmpty() && !IsOrganizationContextValid(*m_documentManagerCompPtr, workspaceId, documentId, contextTenantId)){
		errorMessage = QStringLiteral("An organization can be edited only while you work in it. Switch to the organization first.");
		return istd::IChangeableSharedPtr();
	}

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr);
	if (!documentPtr.IsValid()){
		errorMessage = QStringLiteral("Document not found");
		return istd::IChangeableSharedPtr();
	}

	imtauth::ITenantInfo* tenantPtr = dynamic_cast<imtauth::ITenantInfo*>(documentPtr.GetPtr());
	if (tenantPtr == nullptr){
		errorMessage = QStringLiteral("Invalid document type");
		return istd::IChangeableSharedPtr();
	}

	SyncStoredData(*tenantPtr);

	// Invited users and other non-members do not read the organization before they become active members
	const EditorAccess access = GetEditorAccess(*tenantPtr, gqlRequest);
	if (!tenantPtr->GetTenantId().isEmpty() && !access.isSystemAdmin && !access.isCreator && !access.isOwner && !access.isMember){
		errorMessage = QStringLiteral("Access denied");
		return istd::IChangeableSharedPtr();
	}

	return documentPtr;
}


CTenantCollectionDocumentServiceComp::EditorAccess CTenantCollectionDocumentServiceComp::GetEditorAccess(
			const imtauth::ITenantInfo& tenant,
			const ::imtgql::CGqlRequest& gqlRequest) const
{
	EditorAccess access;

	QByteArray contextUserId;
	QByteArrayList contextUserPermissions;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		contextUserId = gqlContextPtr->GetUserId();
		const imtauth::IUserInfo* contextUserInfoPtr = gqlContextPtr->GetUserInfo();
		if (contextUserInfoPtr != nullptr){
			contextUserPermissions = contextUserInfoPtr->GetPermissions(gqlContextPtr->GetProductId());
			access.isSystemAdmin = contextUserInfoPtr->IsAdmin();
		}
	}

	const QByteArray tenantId = tenant.GetTenantId();
	access.permissions = contextUserPermissions;
	if (tenantId.isEmpty()){
		return access;
	}

	access.isCreator = tenant.GetCreatorId() == contextUserId;
	access.isOwner = tenant.GetOwnerId() == contextUserId;

	if (!access.isSystemAdmin){
		// Scope permissions to the current tenant to prevent cross-tenant leakage.
		QSet<QByteArray> tenantPermissionSet;
		for (const QByteArray& permissionId : tenant.GetTenantPermissions()){
			if (!permissionId.isEmpty()){
				tenantPermissionSet.insert(permissionId);
			}
		}

		QByteArrayList scopedPermissions;
		for (const QByteArray& permissionId : contextUserPermissions){
			// A permission held in the old format ("EditUser") is the one the
			// tenant grants as a path ("/Administration/EditUser"), so the two
			// are matched by the common rule instead of by equality.
			if (imtauth::HasPermission(tenantPermissionSet, permissionId)){
				scopedPermissions.push_back(permissionId);
			}
		}

		access.permissions = scopedPermissions;
	}

	if (m_membershipManagerCompPtr.IsValid()){
		imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->FindMembership(contextUserId, tenantId);
		if (membershipPtr.IsValid() && membershipPtr->IsActive()){
			access.isMember = true;
			access.isAdmin = access.isOwner || access.isCreator
						|| HasAnyOrganizationPermission(membershipPtr->GetOrganizationPermissions(), GetEditOrganizationMemberPermissions());

			// Organization permissions control org-internal operations (member management, roles, groups, etc.)
			// and are not part of the product permissions of the organization.
			if (!access.isSystemAdmin){
				for (const QByteArray& permissionId : membershipPtr->GetOrganizationPermissions()){
					if (!permissionId.isEmpty() && !access.permissions.contains(permissionId)){
						access.permissions.push_back(permissionId);
					}
				}
			}
		}
	}

	return access;
}


bool CTenantCollectionDocumentServiceComp::CommitTenantDocument(
			const QByteArray& workspaceId,
			const QByteArray& documentId,
			const istd::IChangeable& changedDocument,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	const imtauth::ITenantInfo* changedTenantPtr = dynamic_cast<const imtauth::ITenantInfo*>(&changedDocument);
	const bool isStored = changedTenantPtr != nullptr && !changedTenantPtr->GetTenantId().isEmpty();

	// A change the save refuses (a duplicate name, say) is undone below, so it neither stays in the document nor fails every next change
	idoc::IUndoManager* undoManagerPtr = nullptr;
	if (m_documentManagerCompPtr->GetDocumentUndoManager(workspaceId, documentId, undoManagerPtr) != imtdoc::IDocumentService::OS_OK){
		undoManagerPtr = nullptr;
	}
	const int undoStepsBeforeChange = undoManagerPtr != nullptr ? undoManagerPtr->GetAvailableUndoSteps() : 0;

	// The undo buffer drops its oldest step when full, so the step count may not grow: the document is restored from this copy then
	istd::IChangeableSharedPtr previousDocumentPtr;
	if (isStored){
		m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, previousDocumentPtr);
	}

	if (m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, changedDocument) != imtdoc::IDocumentService::OS_OK){
		errorMessage = QStringLiteral("The organization document could not be changed");
		return false;
	}

	// A new organization is saved by the user, a stored one with each change
	if (!isStored){
		return true;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();

	// The validator takes the initiating user from the operation context, it lives until the save task is finished.
	imtbase::COperationContext operationContext;
	if (gqlContextPtr != nullptr){
		const imtauth::CIdentifiableUserInfo* contextIdentifiableUserInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(gqlContextPtr->GetUserInfo());
		if (contextIdentifiableUserInfoPtr != nullptr){
			imtbase::IOperationContext::IdentifableObjectInfo ownerInfo;
			ownerInfo.id = contextIdentifiableUserInfoPtr->GetObjectUuid();
			ownerInfo.name = contextIdentifiableUserInfoPtr->GetName();
			operationContext.SetOperationOwnerId(ownerInfo);
		}

		operationContext.SetTenantId(gqlContextPtr->GetTenantId());
	}

	imtdoc::IDocumentService::TaskParams saveParams;
	saveParams.workspaceId = workspaceId;
	saveParams.documentId = documentId;
	saveParams.operationContextPtr = gqlContextPtr != nullptr ? &operationContext : nullptr;
	saveParams.languageId = gqlContextPtr != nullptr ? gqlContextPtr->GetLanguageId() : QByteArray();
	const QByteArray saveTaskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_SAVE, saveParams);
	const imtdoc::IDocumentService::TaskResult saveResult = m_documentManagerCompPtr->WaitForTaskFinished(saveTaskId);
	if (saveResult.status == imtdoc::IDocumentService::OS_OK){
		return true;
	}

	errorMessage = saveResult.errorMessage.isEmpty() ? QStringLiteral("The organization could not be saved") : saveResult.errorMessage;

	const int changeSteps = undoManagerPtr != nullptr ? undoManagerPtr->GetAvailableUndoSteps() - undoStepsBeforeChange : 0;
	if (changeSteps > 0){
		undoManagerPtr->DoUndo(changeSteps);
	}
	else if (previousDocumentPtr.IsValid()){
		m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, *previousDocumentPtr);
	}

	return false;
}


void CTenantCollectionDocumentServiceComp::SyncStoredData(imtauth::ITenantInfo& tenant) const
{
	const QByteArray tenantId = tenant.GetTenantId();
	if (tenantId.isEmpty() || !m_tenantCollectionCompPtr.IsValid()){
		return;
	}

	imtbase::IObjectCollection::DataPtr storedDataPtr;
	if (!m_tenantCollectionCompPtr->GetObjectData(tenantId, storedDataPtr)){
		return;
	}

	const imtauth::ITenantInfo* storedTenantPtr = dynamic_cast<const imtauth::ITenantInfo*>(storedDataPtr.GetPtr());
	if (storedTenantPtr == nullptr){
		return;
	}

	if (!storedTenantPtr->GetOwnerId().isEmpty()){
		tenant.SetOwnerId(storedTenantPtr->GetOwnerId());
	}

	tenant.SetTenantPermissions(storedTenantPtr->GetTenantPermissions());

	// Also changed by the tenant manager (UpdateTenant, SetTenantActive): an older open copy must not save them back
	tenant.SetTenantName(storedTenantPtr->GetTenantName());
	tenant.SetTenantDescription(storedTenantPtr->GetTenantDescription());
	tenant.SetActive(storedTenantPtr->IsActive());
}


void CTenantCollectionDocumentServiceComp::WriteAuditEvent(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArray& eventId,
			const QByteArray& subjectId,
			const QString& text) const
{
	WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, eventId, subjectId, text);
}


bool CTenantCollectionDocumentServiceComp::RevokeInvitationsSentBy(
			const ::imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArray& invitedByUserId,
			const QByteArray& revokedByUserId) const
{
	if (!m_invitationManagerCompPtr.IsValid()){
		return true;
	}

	QByteArrayList revokedUserIds;
	const bool areInvitationsRevoked = m_invitationManagerCompPtr->RevokeInvitationsSentBy(tenantId, invitedByUserId, revokedByUserId, &revokedUserIds);
	for (const QByteArray& revokedUserId : revokedUserIds){
		WriteAuditEvent(gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_invitationRevoked, revokedUserId);
	}

	return areInvitationsRevoked;
}


} // namespace imtauthgql

