// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CUserCollectionDocumentServiceComp.h>


// Qt includes
#include <QMutexLocker>
#include <QSet>
#include <QUuid>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/PasswordHashUtils.h>
#include <imtauth/PasswordPolicyUtils.h>
#include <imtauth/SecurityAudit.h>
#include <imtauth/UserSessions.h>
#include <imtauth/imtauth.h>
#include <imtdoc/CDocumentClosedEvent.h>
#include <imtdoc/CDocumentCreatedEvent.h>
#include <imtdoc/CDocumentOpenedEvent.h>
#include <imtdoc/CDocumentSavedEvent.h>
#include <imtdoc/imtdoc.h>
#include <imtgql/IGqlContext.h>
#include <imtauth/AuditLog.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/AuditLogAccess.h>
#include <imtauthgql/CAssignmentCollector.h>
#include <imtservergql/imtservergql.h>
#include <istd/IChangeable.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserCollectionDocumentService.h>


namespace imtauthgql
{


// protected methods

// reimplemented (CUserCollectionDocumentServiceGqlHandlerCompBase)

sdl::V1_0::imtauth::CUserData CUserCollectionDocumentServiceComp::OnGetUserRepresentation(
		const sdl::V1_0::imtauth::CGetUserRepresentationGqlRequest& getUserRepresentationRequest,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& errorMessage) const
{
	sdl::V1_0::imtauth::GetUserRepresentationRequestArguments arguments = getUserRepresentationRequest.GetRequestedArguments();
	QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	QByteArray objectId;
	if (arguments.input->id){
		objectId = *arguments.input->id;
	}

	if (objectId.isEmpty()){
		errorMessage = QStringLiteral("Missing document ID");
		return sdl::V1_0::imtauth::CUserData();
	}

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, objectId, documentPtr);
	if (!documentPtr.IsValid()){
		errorMessage = QStringLiteral("Document not found");
		return sdl::V1_0::imtauth::CUserData();
	}

	const imtauth::CIdentifiableUserInfo* userPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(documentPtr.GetPtr());
	if (userPtr == nullptr){
		errorMessage = QStringLiteral("Invalid document type");
		return sdl::V1_0::imtauth::CUserData();
	}

	// Apply tenant isolation (same as collection/profile paths) so that only
	// roles/groups/permissions bound to the request's tenant (or globals for
	// No Organization) are returned. This prevents leaking IDs from other tenants.
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	QByteArray currentTenantId;
	QByteArray currentProductId;
	if (gqlContextPtr != nullptr){
		currentTenantId = gqlContextPtr->GetTenantId();
		currentProductId = gqlContextPtr->GetProductId();
	}

	imtauth::ITenantEntityBindingManager* bindingPtr = m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr;
	imtauth::IDelegatedAccess* delegatedPtr = m_delegatedAccessCompPtr.IsValid() ? m_delegatedAccessCompPtr.GetPtr() : nullptr;

	bool isComplete = true;
	istd::IChangeableUniquePtr tenantAdapted = AdaptUserForTenant(
				userPtr->GetObjectUuid(),
				*static_cast<const istd::IChangeable*>(documentPtr.GetPtr()),
				currentTenantId,
				currentProductId,
				bindingPtr,
				delegatedPtr,
				&isComplete);
	if (!isComplete){
		// Shown without a part of them, the next save would take the missing roles and groups away
		errorMessage = QStringLiteral("The roles and groups of the user could not be read. Please try again.");

		return sdl::V1_0::imtauth::CUserData();
	}

	const imtauth::IUserInfo* effectiveUserPtr = userPtr;
	if (tenantAdapted.IsValid()){
		effectiveUserPtr = dynamic_cast<const imtauth::IUserInfo*>(tenantAdapted.GetPtr());
		if (effectiveUserPtr == nullptr){
			effectiveUserPtr = userPtr;
		}
	}

	sdl::V1_0::imtauth::CUserData response;
	response.id = userPtr->GetObjectUuid();
	response.name = userPtr->GetName();
	response.username = userPtr->GetId();
	response.email = userPtr->GetMail();
	response.enabled = bool(userPtr->IsEnabled());

	// Roles and permissions of the request's product only. Other products are not
	// just invisible here, they must not round-trip: OnUpdateUserFromRepresentation
	// writes the direct roles back with SetRoles(userData.productId, ...), so a
	// cross-product list would be re-filed under the current product on the next save.
	response.productId = currentProductId;

	// Delegated roles added by the tenant adaptation are not direct, so they do not round-trip.
	const imtauth::IPrincipal::RoleIds directRoles = userPtr->GetRoles(currentProductId);
	CAssignmentCollector collector;
	collector.SetTenantScope(bindingPtr, currentTenantId);
	collector.CollectUser(*effectiveUserPtr, effectiveUserPtr->GetRoles(currentProductId), directRoles, currentProductId);
	collector.FillUser(response);

	response.systemInfos.Emplace();
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : userPtr->GetSystemInfos()){
		sdl::V1_0::imtauth::CSystemInfo systemEntry;
		systemEntry.id = systemInfo.systemId;
		systemEntry.name = systemInfo.systemName;
		systemEntry.enabled = systemInfo.enabled;
		response.systemInfos->push_back(systemEntry);
	}

	// The lock is kept by the login, not by the document
	if (m_accountLockoutControllerCompPtr.IsValid() && !userPtr->GetId().isEmpty()){
		qint64 remainingSecs = 0;
		sdl::V1_0::imtauth::CAccountLock accountLock;
		accountLock.locked = m_accountLockoutControllerCompPtr->IsAccountLocked(userPtr->GetId(), &remainingSecs);
		if (*accountLock.locked){
			accountLock.remainingSecs = int(remainingSecs);
		}
		response.accountLock = accountLock;
	}

	response.accountStateReadOnly = !IsSuperuserRequest(gqlRequest);

	QString accountError;
	response.accountReadOnly = !IsNewDocument(objectId)
				&& !CheckSharedUserChange(gqlContextPtr, bindingPtr, userPtr->GetObjectUuid(), *userPtr, s_changeUserPermission, accountError);

	return response;
}


sdl::V1_0::imtbase::CDocumentOperationStatus CUserCollectionDocumentServiceComp::OnUpdateUserFromRepresentation(
		const sdl::V1_0::imtauth::CUpdateUserFromRepresentationGqlRequest& updateUserFromRepresentationRequest,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& errorMessage) const
{
	sdl::V1_0::imtauth::UpdateUserFromRepresentationRequestArguments arguments = updateUserFromRepresentationRequest.GetRequestedArguments();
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

	// The user is saved in the organization of the session (empty outside organizations); the input may only repeat it
	const imtgql::IGqlContext* sessionContextPtr = gqlRequest.GetRequestContext();
	const QByteArray tenantId = sessionContextPtr != nullptr ? sessionContextPtr->GetTenantId() : QByteArray();
	if (arguments.input->tenantId && !(*arguments.input->tenantId).isEmpty() && *arguments.input->tenantId != tenantId){
		errorMessage = QStringLiteral("The user can be saved only in the organization of the session");
		response.message = errorMessage;

		return response;
	}

	// A new user created by an organization joins it unless he is created as an external user; the last request before the save decides
	const bool joinsOrganization = !arguments.input->membership || *arguments.input->membership;
	{
		QMutexLocker locker(&m_pendingTenantIdsMutex);
		if (!tenantId.isEmpty() && joinsOrganization && m_newDocumentIds.contains(documentId)){
			m_pendingTenantIds.insert(documentId, PendingMembership{tenantId, GetAuditActorId(gqlRequest)});
		}
		else{
			m_pendingTenantIds.remove(documentId);
		}
	}

	QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	// For tenant-aware delta updates of roles/groups/perms we need the binding manager
	// (prevents stripping assignments from other tenants and rejects cross-tenant IDs).
	imtauth::ITenantEntityBindingManager* bindingPtr = m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr;
	const QByteArray rolesEntity = QByteArrayLiteral("Roles");
	// Must match the Groups collection's SQL table name ("UserGroups"), since
	// CSqlDatabaseDocumentDelegateComp::CreateTenantBindingInsertQuery stores
	// TenantEntityBindings.EntityType as GetTableName(), not the collection ID.
	const QByteArray groupsEntity = QByteArrayLiteral("UserGroups");

	// What OnGetUserRepresentation shows, also outside of organizations: there the roles and groups of the organizations
	// are hidden, so a save without them is no removal. A binding that could not be read counts as hidden.
	auto selectShownInTenant = [&](const QByteArray& entityType, const QByteArrayList& entityIds){
		return SelectEntitiesForTenant(bindingPtr, tenantId, entityType, entityIds);
	};

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr);
	if (!documentPtr.IsValid()){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	imtauth::CIdentifiableUserInfo* userPtr = dynamic_cast<imtauth::CIdentifiableUserInfo*>(documentPtr.GetPtr());
	if (userPtr == nullptr){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	sdl::V1_0::imtauth::CUserData userData;
	if (arguments.input->user){
		userData = *arguments.input->user;
	}

	const QByteArray contextProductId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetProductId() : QByteArray();
	const QByteArrayList previousPermissions = userPtr->GetPermissions(contextProductId);
	const istd::IChangeableUniquePtr previousPtr = userPtr->CloneMe();
	const imtauth::IUserInfo* previousUserPtr = dynamic_cast<const imtauth::IUserInfo*>(previousPtr.GetPtr());
	if (previousUserPtr == nullptr){
		errorMessage = QStringLiteral("Unable to copy the user");
		return response;
	}

	// A stored user keeps its UUID: the editor sends the ID of its own representation.
	if (userData.id && userPtr->GetObjectUuid().isEmpty()){
		userPtr->SetObjectUuid(*userData.id);
	}
	if (userData.name){
		userPtr->SetName(*userData.name);
	}
	if (userData.email){
		userPtr->SetMail(*userData.email);
	}
	// The password hash includes the login, so a renamed user with an unchanged password is recognized below
	const QByteArray previousUsername = userPtr->GetId();

	if (userData.username){
		userPtr->SetId(*userData.username);
	}
	// Only the superuser may change the account state; for anyone else the field is ignored.
	if (userData.enabled && (*userData.enabled != userPtr->IsEnabled()) && IsSuperuserRequest(gqlRequest)){
		userPtr->SetEnabled(*userData.enabled);
	}

	// Handle system info: remove existing systems and apply the new ones
	imtauth::IUserInfo::SystemInfoList currentSystemList = userPtr->GetSystemInfos();
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : currentSystemList){
		while (userPtr->RemoveFromSystem(systemInfo.systemId)){}
	}

	if (userData.systemInfos){
		QSet<QByteArray> seenSystemIds;
		for (const istd::TNullableValue<sdl::V1_0::imtauth::CSystemInfo>& sdlSystemInfo : *userData.systemInfos){
			if (!sdlSystemInfo.HasValue()){
				continue;
			}

			imtauth::IUserInfo::SystemInfo systemInfo;
			if (sdlSystemInfo->id){
				systemInfo.systemId = *sdlSystemInfo->id;
			}

			const QByteArray systemKey = systemInfo.systemId.isEmpty()
					? QByteArrayLiteral("__internal__")
					: systemInfo.systemId;
			if (seenSystemIds.contains(systemKey)){
				continue;
			}
			seenSystemIds.insert(systemKey);

			if (!systemInfo.systemId.isEmpty() && sdlSystemInfo->name){
				systemInfo.systemName = *sdlSystemInfo->name;
			}
			if (sdlSystemInfo->enabled){
				systemInfo.enabled = *sdlSystemInfo->enabled;
			}

			userPtr->AddToSystem(systemInfo);
		}

		if (seenSystemIds.isEmpty()){
			imtauth::IUserInfo::SystemInfo systemInfo;
			userPtr->AddToSystem(systemInfo);
		}
	}
	else{
		// No system info provided — add default internal system
		imtauth::IUserInfo::SystemInfo systemInfo;
		userPtr->AddToSystem(systemInfo);
	}

	// Handle password: hash when user is in internal system (empty systemId, enabled)
	if (userData.password){
		QByteArray username = userPtr->GetId();
		if (!username.isEmpty()){
			for (const imtauth::IUserInfo::SystemInfo& systemInfo : userPtr->GetSystemInfos()){
				if (systemInfo.enabled && systemInfo.systemId.isEmpty()){
					const QByteArray password = userData.password->toUtf8();
					if (password.isEmpty()){
						break;
					}

					if (!m_passwordHasherCompPtr.IsValid() && !m_hashCalculatorCompPtr.IsValid()){
						response.message = QStringLiteral("The password could not be set: no password hashing is configured");
						return response;
					}

					// The editor sends the whole representation on every change: only a different password is a new one.
					// The stored hash was made under the previous login (only the older format includes the login).
					const QByteArray oldPasswordHash = userPtr->GetPasswordHash();
					const imtcrypt::IPasswordHasher::VerificationResult result = imtauth::VerifyPasswordHash(
								m_passwordHasherCompPtr.GetPtr(), m_hashCalculatorCompPtr.GetPtr(), previousUsername, password, oldPasswordHash);
					const bool isSamePassword = imtauth::IsPasswordMatch(result);
					const bool isRenamed = previousUsername != username;

					// The same password in a new format, or a hash of the older format under the new login: not a password change.
					// A new format is only stored when the store can also replace the old hash in the retained revisions, unless
					// the login changed and the old hash, which includes the login, would no longer verify.
					const bool needsNewHash = isSamePassword
								&& ((result == imtcrypt::IPasswordHasher::VR_MATCH_NEEDS_REHASH && (m_passwordHashStoreCompPtr.IsValid() || isRenamed))
											|| (!m_passwordHasherCompPtr.IsValid() && isRenamed));
					if (isSamePassword && !needsNewHash){
						break;
					}

					if (!isSamePassword){
						QStringList violatedRuleIds;
						if (!imtauth::CheckNewPassword(m_passwordPolicyCompPtr.GetPtr(), *userPtr, username, *userData.password, violatedRuleIds)){
							response.message = QStringLiteral("The password does not fulfill the password policy (%1)").arg(violatedRuleIds.join(", "));
							return response;
						}
					}

					const QByteArray passwordHash = imtauth::CreatePasswordHash(m_passwordHasherCompPtr.GetPtr(), m_hashCalculatorCompPtr.GetPtr(), username, password);
					if (passwordHash.isEmpty()){
						response.message = QStringLiteral("The password could not be hashed");
						return response;
					}

					if (isSamePassword){
						// The stored user and its retained revisions must not keep the old verifier of the same password.
						// Replaced in the storage before the document is saved only for a hash without the login: a hash of
						// the older format under a new login is saved together with the renamed user.
						if (m_passwordHasherCompPtr.IsValid() && m_passwordHashStoreCompPtr.IsValid() && !userPtr->GetObjectUuid().isEmpty()){
							if (!m_passwordHashStoreCompPtr->ReplacePasswordHash(userPtr->GetObjectUuid(), oldPasswordHash, passwordHash)){
								response.message = QStringLiteral("The password hash could not be renewed");
								return response;
							}
						}

						// Also in the password history of the edited user: saved with the old hash in it, the user would write
						// back the verifier that the store has just replaced
						imtauth::ReplacePasswordHashOfUser(*userPtr, oldPasswordHash, passwordHash);
					}
					else{
						// Only a password set for somebody else is temporary
						const bool isOwnAccount = !previousUsername.isEmpty() && GetUserId(gqlRequest) == previousUsername;
						if (isOwnAccount){
							imtauth::StoreNewPasswordHash(*userPtr, passwordHash, m_passwordPolicyCompPtr.GetPtr());
						}
						else{
							imtauth::StoreAssignedPasswordHash(*userPtr, passwordHash, m_passwordPolicyCompPtr.GetPtr());
						}

						// The sessions are closed when the document is saved; an administrator editing himself stays signed in
						QByteArray keptSessionId;
						imtauth::SessionTokenClaims claims;
						const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
						if (isOwnAccount && gqlContextPtr != nullptr && imtauth::ParseSessionTokenClaims(gqlContextPtr->GetToken(), claims)){
							keptSessionId = claims.sessionId;
						}

						QMutexLocker locker(&m_pendingTenantIdsMutex);
						m_pendingSessionRevocations.insert(documentId, keptSessionId);
					}

					break;
				}
			}
		}
	}

	if (userData.groups){
		// Tenant-isolated group sync: only add/remove groups that are visible
		// for the current tenant. Assignments from other tenants are preserved.
		imtauth::IUserGroupInfo::GroupIds currentGroups = userPtr->GetGroups();
		const QByteArrayList directGroups = CAssignmentCollector::GetDirectIds(userData.groups);
		const QSet<QByteArray> shownGroups = selectShownInTenant(groupsEntity, currentGroups + directGroups);
		QList<QByteArray> newGroupsList;
		for (const QByteArray& gid : directGroups){
			if (shownGroups.contains(gid)){
				newGroupsList.append(gid);
			}
		}
		for (const QByteArray& currentGroupId : currentGroups){
			if (shownGroups.contains(currentGroupId) && !newGroupsList.contains(currentGroupId)){
				userPtr->RemoveFromGroup(currentGroupId);
			}
		}
		for (const QByteArray& newGroupId : newGroupsList){
			if (!currentGroups.contains(newGroupId)){
				userPtr->AddToGroup(newGroupId);
			}
		}
	}

	if (userData.roles){
		QByteArray productId;
		if (userData.productId){
			productId = *userData.productId;
		}
		if (!CheckAdministeredProduct(gqlRequest.GetRequestContext(), productId, errorMessage)){
			return response;
		}
		// Delta update only for tenant-visible roles to avoid overwriting
		// role assignments that belong to other tenants for the same product.
		imtauth::IPrincipal::RoleIds currentRoles = userPtr->GetRoles(productId);
		const QByteArrayList directRoles = CAssignmentCollector::GetDirectIds(userData.roles);
		const QSet<QByteArray> shownRoles = selectShownInTenant(rolesEntity, currentRoles + directRoles);
		imtauth::IPrincipal::RoleIds incomingRoles;
		for (const QByteArray& rid : directRoles){
			if (shownRoles.contains(rid)){
				incomingRoles.append(rid);
			}
		}
		imtauth::IPrincipal::RoleIds finalRoles;
		for (const QByteArray& cr : currentRoles){
			if (!shownRoles.contains(cr) || incomingRoles.contains(cr)){
				finalRoles.append(cr);
			}
		}
		for (const QByteArray& nr : incomingRoles){
			if (!finalRoles.contains(nr)){
				finalRoles.append(nr);
			}
		}
		userPtr->SetRoles(productId, finalRoles);
	}

	if (!CheckAddedRolesOfProducts(userPtr->GetRoleProvider(), previousUserPtr, *userPtr, errorMessage)){
		return response;
	}

	if (!CheckGrantedPermissions(gqlRequest.GetRequestContext(), previousPermissions, userPtr->GetPermissions(contextProductId), errorMessage)){
		return response;
	}

	// The account of a new user belongs to its creator, but the creator is recorded only on the first save
	if (!IsNewDocument(documentId)
				&& !CheckUserAccountChange(gqlRequest.GetRequestContext(), bindingPtr, userPtr->GetObjectUuid(), *previousUserPtr, *userPtr, errorMessage)){
		return response;
	}

	if (!CheckJoinedUserGroups(gqlRequest.GetRequestContext(), userPtr->GetUserGroupProvider(), previousUserPtr->GetGroups(), userPtr->GetGroups(), errorMessage)){
		return response;
	}

	if (m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, *documentPtr) != imtdoc::IDocumentService::OS_OK){
		errorMessage = QStringLiteral("Unable to update document data. Error: SetDocumentData failed");
		response.message = errorMessage;
		return response;
	}

	if (m_securityAuditLogCompPtr.IsValid()){
		// Reported when the document is saved (ProcessEvent), by comparing the saved user with the user as last saved:
		// a change that is never saved or that is undone is no event. The baseline is the user before its first change.
		QMutexLocker locker(&m_pendingTenantIdsMutex);
		m_auditDocumentUserIds[documentId].insert(workspaceId);

		// A change by another user, in another organization or product starts a run of its own, so that each change is
		// reported for the organization it was made in
		const QByteArray actorId = GetUserId(gqlRequest);
		QList<AuditBaseline>& baselines = m_auditBaselines[documentId];
		if (		baselines.isEmpty()
					|| baselines.last().actorId != actorId
					|| baselines.last().tenantId != tenantId
					|| baselines.last().permissionsProductId != contextProductId){
			AuditBaseline baseline;
			baseline.userPtr = istd::IChangeableSharedPtr(previousPtr->CloneMe());
			baseline.permissions = previousPermissions;
			baseline.permissionsProductId = contextProductId;
			baseline.isAdmin = previousUserPtr->IsAdmin();
			baseline.actorId = actorId;
			baseline.tenantId = tenantId;
			baselines.append(baseline);
		}

		if (userData.roles){
			const QByteArray rolesProductId = userData.productId ? QByteArray(*userData.productId) : QByteArray();
			if (!baselines.last().rolesProductIds.contains(rolesProductId)){
				baselines.last().rolesProductIds.append(rolesProductId);
			}
		}
	}

	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Success;

	return response;
}


// reimplemented (imtdoc::IDocumentServiceEventHandler)

bool CUserCollectionDocumentServiceComp::ProcessEvent(imtdoc::CEventBase* eventPtr)
{
	if (dynamic_cast<imtdoc::CDocumentOpenedEvent*>(eventPtr) != nullptr || dynamic_cast<imtdoc::CDocumentCreatedEvent*>(eventPtr) != nullptr){
		QMutexLocker locker(&m_pendingTenantIdsMutex);
		if (dynamic_cast<imtdoc::CDocumentCreatedEvent*>(eventPtr) != nullptr){
			m_newDocumentIds.insert(eventPtr->GetDocumentId());
		}

		if (m_securityAuditLogCompPtr.IsValid()){
			m_auditDocumentUserIds[eventPtr->GetDocumentId()].insert(eventPtr->GetWorkspaceId());
		}

		return true;
	}

	if (dynamic_cast<imtdoc::CDocumentClosedEvent*>(eventPtr) != nullptr){
		// Changes that were never saved are dropped with the document; a document still open elsewhere keeps them
		const QByteArray documentId = eventPtr->GetDocumentId();
		QMutexLocker locker(&m_pendingTenantIdsMutex);

		// A new document is held by the workspace that created it only
		m_newDocumentIds.remove(documentId);
		m_pendingTenantIds.remove(documentId);

		auto userIdsIt = m_auditDocumentUserIds.find(documentId);
		if (userIdsIt != m_auditDocumentUserIds.end()){
			userIdsIt->remove(eventPtr->GetWorkspaceId());
			if (!userIdsIt->isEmpty()){
				return true;
			}

			m_auditDocumentUserIds.erase(userIdsIt);
		}

		m_auditBaselines.remove(documentId);
		m_pendingSessionRevocations.remove(documentId);

		return true;
	}

	imtdoc::CDocumentSavedEvent* savedEventPtr = dynamic_cast<imtdoc::CDocumentSavedEvent*>(eventPtr);
	if (savedEventPtr == nullptr){
		return true;
	}

	QByteArray documentId = savedEventPtr->GetDocumentId();
	QByteArray workspaceId = savedEventPtr->GetWorkspaceId();

	const istd::IChangeableSharedPtr savedDocumentPtr = savedEventPtr->GetSavedDocumentData();
	const imtauth::IUserInfo* savedUserPtr = dynamic_cast<const imtauth::IUserInfo*>(savedDocumentPtr.GetPtr());
	if (savedUserPtr != nullptr){
		ReportSavedUserChanges(documentId, *savedUserPtr);
	}

	// The saved user is stored under this collection element ID
	const QByteArray objectId = imtdoc::SourceRefToObjectId(savedEventPtr->GetDocumentSourceRef());
	if (objectId.isEmpty()){
		return true;
	}

	bool isPasswordChanged = false;
	QByteArray keptSessionId;
	{
		QMutexLocker locker(&m_pendingTenantIdsMutex);
		isPasswordChanged = m_pendingSessionRevocations.contains(documentId);
		keptSessionId = m_pendingSessionRevocations.take(documentId);
	}

	// The sessions opened with the old password are closed once the new one is stored
	if (isPasswordChanged && m_sessionCollectionCompPtr.IsValid()
				&& !imtauth::UserSessions::RemoveUserSessions(*m_sessionCollectionCompPtr, objectId, keptSessionId)){
		SendErrorMessage(0, QStringLiteral("The sessions of user '%1' could not be closed after the password change").arg(QString::fromUtf8(objectId)), "CUserCollectionDocumentServiceComp");
	}

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr);
	imtauth::CIdentifiableUserInfo* userPtr = dynamic_cast<imtauth::CIdentifiableUserInfo*>(documentPtr.GetPtr());

	// Only the first save of a new user adds him to the organization: a stored user saved again from an organization does not join it
	PendingMembership pendingMembership;
	{
		QMutexLocker locker(&m_pendingTenantIdsMutex);
		m_newDocumentIds.remove(documentId);
		pendingMembership = m_pendingTenantIds.take(documentId);
	}
	const QByteArray& tenantId = pendingMembership.tenantId;

	if (userPtr == nullptr){
		return true;
	}

	// A new user is inserted under an ID generated by the collection, not under the UUID sent by the client.
	// References to the user (e.g. memberships) use its UUID, so it must be the element ID.
	if (userPtr->GetObjectUuid() != objectId){
		userPtr->SetObjectUuid(objectId);

		m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, *documentPtr);

		imtdoc::IDocumentService::TaskParams saveParams;
		saveParams.workspaceId = workspaceId;
		saveParams.documentId = documentId;
		QByteArray saveTaskId = m_documentManagerCompPtr->BeginDocumentTask(imtdoc::IDocumentService::TT_SAVE, saveParams);
		m_documentManagerCompPtr->WaitForTaskFinished(saveTaskId);
	}

	if (tenantId.isEmpty() || !m_membershipManagerCompPtr.IsValid()){
		return true;
	}

	// Check if user is already a member of this tenant
	if (m_membershipManagerCompPtr->IsMember(objectId, tenantId)){
		return true;
	}

	QByteArray membershipId = m_membershipManagerCompPtr->AddMembership(objectId, tenantId);
	if (membershipId.isEmpty()){
		SendWarningMessage(0, QStringLiteral("Auto-membership creation failed for user '%1' in tenant '%2'").arg(QString::fromUtf8(objectId), QString::fromUtf8(tenantId)), "CUserCollectionDocumentServiceComp");
	}
	else{
		imtauth::WriteAuditMessage(
					m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr,
					imtauth::AuditLogTypes::s_application,
					tenantId,
					imtauth::ApplicationAuditEvents::s_memberAdded,
					pendingMembership.actorId,
					objectId);
	}

	return true;
}


// private methods

bool CUserCollectionDocumentServiceComp::IsNewDocument(const QByteArray& documentId) const
{
	QMutexLocker locker(&m_pendingTenantIdsMutex);

	return m_newDocumentIds.contains(documentId);
}


void CUserCollectionDocumentServiceComp::ReportSavedUserChanges(const QByteArray& documentId, const imtauth::IUserInfo& savedUser) const
{
	if (!m_securityAuditLogCompPtr.IsValid()){
		return;
	}

	QList<AuditBaseline> baselines;
	{
		QMutexLocker locker(&m_pendingTenantIdsMutex);
		auto baselinesIt = m_auditBaselines.find(documentId);
		if (baselinesIt == m_auditBaselines.end() || baselinesIt->isEmpty()){
			return;
		}

		baselines = *baselinesIt;

		// The saved user is the baseline of the next save; in single-copy mode the other users of the document see no change
		const AuditBaseline& lastBaseline = baselines.last();
		AuditBaseline nextBaseline;
		nextBaseline.userPtr = istd::IChangeableSharedPtr(savedUser.CloneMe());
		nextBaseline.permissions = savedUser.GetPermissions(lastBaseline.permissionsProductId);
		nextBaseline.permissionsProductId = lastBaseline.permissionsProductId;
		nextBaseline.isAdmin = savedUser.IsAdmin();
		nextBaseline.actorId = lastBaseline.actorId;
		nextBaseline.tenantId = lastBaseline.tenantId;
		*baselinesIt = QList<AuditBaseline>{nextBaseline};
	}

	// A run ends where the next one starts; the last one ends at the saved user
	const auto* originalPtr = dynamic_cast<const imtauth::IUserInfo*>(baselines.first().userPtr.GetPtr());
	if (originalPtr == nullptr){
		return;
	}

	imtauth::UserAuditChanges changes{*originalPtr, savedUser, baselines.first().isAdmin};
	for (const AuditBaseline& baseline : std::as_const(baselines)){
		if (!changes.originalPermissions.contains(baseline.permissionsProductId)){
			changes.originalPermissions.insert(baseline.permissionsProductId, baseline.permissions);
		}
	}

	QList<imtauth::ISecurityAuditLog::Event> pending;
	for (qsizetype index = baselines.size(); index-- > 0;){
		const AuditBaseline& baseline = baselines[index];
		const imtauth::IUserInfo* previousUserPtr = dynamic_cast<const imtauth::IUserInfo*>(baseline.userPtr.GetPtr());
		const imtauth::IUserInfo* currentUserPtr = (index + 1 < baselines.size())
					? dynamic_cast<const imtauth::IUserInfo*>(baselines[index + 1].userPtr.GetPtr())
					: &savedUser;
		if (previousUserPtr == nullptr || currentUserPtr == nullptr){
			continue;
		}

		const QList<imtauth::ISecurityAuditLog::Event> events = imtauth::CreateUserChangeAuditEvents(
					*previousUserPtr,
					baseline.permissions,
					*currentUserPtr,
					baseline.permissionsProductId,
					baseline.rolesProductIds,
					baseline.isAdmin,
					baseline.actorId,
					changes);
		for (auto it = events.crbegin(); it != events.crend(); ++it){
			pending.prepend(*it);
			pending.first().tenantId = baseline.tenantId;
		}
	}

	for (const auto& event : std::as_const(pending)){
		m_securityAuditLogCompPtr->ReportSecurityEvent(event);
	}
}


} // namespace imtauthgql
