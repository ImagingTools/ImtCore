// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CProfileControllerComp.h>
#include <imtauthgql/imtauthgql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Profile.h>


// STL includes
#include <algorithm>

// Qt includes
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

// ACF includes
#include <iprm/CParamsSet.h>
#include <iprm/CIdParam.h>

// ImtCore includes
#include <imtgql/imtgql.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CUserVerification.h>
#include <imtauth/UserIdentifiers.h>
#include <imtbase/COperationContext.h>
#include <imtbase/UpdateRevisionBase.h>
#include <imtbase/CObjectCollection.h>
#include <imtlic/IFeatureInfo.h>
#include <GeneratedFiles/imtlicsdl/SDL/1.0/CPP/Features.h>


namespace imtauthgql
{


// protected methods

// reimplemented (icomp::CComponentBase)

void CProfileControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_pendingMailsPtr = m_pendingConfirmationStoreCompPtr.IsValid()
				? m_pendingConfirmationStoreCompPtr.GetPtr()
				: &m_localPendingMails;
}


// reimplemented (sdl::V1_0::imtauth::CProfileGqlHandlerCompBase)

sdl::V1_0::imtauth::CProfileData CProfileControllerComp::OnGetProfile(
			const sdl::V1_0::imtauth::CGetProfileGqlRequest& getProfileRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CProfileData profileData;

	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' was not set", "CProfileControllerComp");
		return sdl::V1_0::imtauth::CProfileData();
	}

	sdl::V1_0::imtauth::GetProfileRequestArguments arguments = getProfileRequest.GetRequestedArguments();
	if (!arguments.input.has_value() || !arguments.input->id || arguments.input->id->isEmpty()){
		errorMessage = QStringLiteral("Profile user id is required");
		return profileData;
	}

	const QByteArray objectId = *arguments.input->id;

	QByteArray productId;
	if (arguments.input->productId){
		productId = *arguments.input->productId;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();

	// A profile is shown to its user and to the superuser only
	const QByteArray requestUserId = (gqlContextPtr != nullptr) ? gqlContextPtr->GetUserId() : QByteArray();
	if ((requestUserId.isEmpty() || requestUserId != objectId) && !IsSuperuserRequest(gqlRequest)){
		errorMessage = QStringLiteral("Unable to get a profile info. Error: Only the superuser can see the profile of another user");
		SendWarningMessage(0, errorMessage, "CProfileControllerComp");

		return sdl::V1_0::imtauth::CProfileData();
	}

	const imtauth::IUserInfo* userInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to get a profile info. Error: User with ID '%1' does not exists").arg(objectId);
		SendErrorMessage(0, errorMessage, "CProfileControllerComp");
		return sdl::V1_0::imtauth::CProfileData();
	}

	// Apply tenant-based adaptation to the user data (roles/groups/permissions
	// + delegated role enrichment). This is the same logic used by
	// CUserCollectionControllerComp::CreateAdaptedObjectData.
	// We obtain an (optionally cloned) version whose GetRoles/GetGroups/GetPermissions
	// already reflect only what is visible for the current tenant (or globals
	// for No Organization).
	QByteArray currentTenantId;
	if (gqlContextPtr != nullptr){
		currentTenantId = gqlContextPtr->GetTenantId();
	}
	const QByteArray currentProductId = productId.isEmpty() && !currentTenantId.isEmpty() ? gqlContextPtr->GetProductId() : productId;

	imtauth::ITenantEntityBindingManager* bindingPtr = m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr;
	imtauth::IDelegatedAccess* delPtr = m_delegatedAccessCompPtr.IsValid() ? m_delegatedAccessCompPtr.GetPtr() : nullptr;
	imtauth::IRoleInfoProvider* roleProvPtr = m_roleInfoProviderCompPtr.IsValid() ? m_roleInfoProviderCompPtr.GetPtr() : nullptr;

	bool isComplete = true;
	istd::IChangeableUniquePtr adaptedPtr;
	const imtauth::IUserInfo* effectiveUserPtr = &GetTenantAdaptedUser(
				objectId,
				*userInfoPtr,
				currentTenantId,
				currentProductId,
				bindingPtr,
				delPtr,
				adaptedPtr,
				&isComplete);

	imtauth::IUserInfo::SystemInfoList systemInfoList = userInfoPtr->GetSystemInfos();
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : std::as_const(systemInfoList)){
		if (systemInfo.enabled){
			profileData.systemId = QByteArray(systemInfo.systemId);
			break;
		}
	}

	profileData.id = QByteArray(objectId);
	profileData.name = QString(userInfoPtr->GetName());
	profileData.email = QString(userInfoPtr->GetMail());
	profileData.username = QString(userInfoPtr->GetId());

	if (gqlContextPtr != nullptr){
		profileData.currentTenantId = gqlContextPtr->GetTenantId();
	}

	// =========================================================================
	// TENANT-SCOPED PROFILE DATA (Roles / Permissions / Groups)
	// =========================================================================
	//
	// The goal of the logic below is to make the data returned by GetProfile
	// depend on the currently selected tenant (including the special "No
	// Organization" case when tenantId is empty).
	//
	// Requirements:
	//   - When a real tenant is selected → return only Roles, Permissions and
	//     Groups that are relevant inside that tenant.
	//   - When "No Organization" is selected (empty tenantId) → return ONLY
	//     items that are available to the user OUTSIDE of any tenant
	//     (both direct organizations and delegated/foreign organizations).
	//
	// How it works:
	// The actual work is delegated to the shared AdaptUserForTenant helper
	// (extracted to imtauthgql.h and also used by CUserCollectionControllerComp).
	// It performs binding-based filtering for the current tenant (or globals)
	// plus delegated role enrichment.
	// =========================================================================

	// Roles of the adapted user; the delegated ones it was given are not its own. Group roles come through its groups.
	CAssignmentCollector collector;
	collector.SetTenantScope(bindingPtr, currentTenantId);
	collector.CollectUser(*effectiveUserPtr, effectiveUserPtr->GetRoles(currentProductId), userInfoPtr->GetRoles(currentProductId), currentProductId);
	collector.FillUser(profileData);

	// The collector walks parent roles without the tenant bindings, so only what is held in the tenant stays.
	QByteArrayList permissions = GetTenantUserPermissions(*effectiveUserPtr, currentTenantId, currentProductId, bindingPtr, roleProvPtr, &isComplete);
	if (!isComplete){
		errorMessage = QStringLiteral("Unable to read organization permissions.");

		return sdl::V1_0::imtauth::CProfileData();
	}
	if (!currentTenantId.isEmpty() && currentProductId == gqlContextPtr->GetProductId()){
		permissions = imtgql::CollectTenantScopedPermissions(*gqlContextPtr, permissions);
		if (objectId == requestUserId && gqlContextPtr->IsTenantOwner()){
			permissions = imtgql::CollectTenantOwnerPermissions(*gqlContextPtr);
		}
		if (gqlContextPtr->HasPermissionBoundary()){
			const QByteArrayList boundary = gqlContextPtr->GetPermissionBoundary();
			permissions.removeIf([&boundary](const QByteArray& id){ return !boundary.contains(id); });
		}
	}
	imtsdl::TElementList<sdl::V1_0::imtauth::CAssignment> permissionList;
	QByteArrayList listedIds;
	for (const istd::TNullableValue<sdl::V1_0::imtauth::CAssignment>& assignment : *profileData.permissions){
		if (assignment.HasValue() && assignment->id && permissions.contains(*assignment->id)){
			permissionList << *assignment;
			listedIds << *assignment->id;
		}
	}

	// The permissions the contracts of its organizations delegate come through no role or group of the user
	for (const QByteArray& permissionId : permissions){
		if (!listedIds.contains(permissionId)){
			sdl::V1_0::imtauth::CAssignment assignment;
			assignment.id = permissionId;
			assignment.direct = false;
			permissionList << assignment;
		}
	}

	imtlic::IProductInfo* productInfoPtr = (gqlContextPtr != nullptr) ? gqlContextPtr->GetProductInfo() : nullptr;
	if (productInfoPtr != nullptr){
		AddRequiredPermissions(
					permissionList,
					*productInfoPtr,
					m_translationManagerCompPtr.IsValid() ? m_translationManagerCompPtr.GetPtr() : nullptr,
					gqlContextPtr->GetLanguageId(),
					gqlContextPtr->GetTenantPermissions());
	}

	profileData.permissions = std::move(permissionList);

	return profileData;
}


sdl::V1_0::imtauth::CGetUserOrganizationsPayload CProfileControllerComp::OnGetUserOrganizations(
			const sdl::V1_0::imtauth::CGetUserOrganizationsGqlRequest& getUserOrganizationsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CGetUserOrganizationsPayload response;
	sdl::V1_0::imtauth::GetUserOrganizationsRequestArguments arguments = getUserOrganizationsRequest.GetRequestedArguments();
	if (!arguments.input.has_value() || !arguments.input->id || arguments.input->id->isEmpty()){
		errorMessage = QStringLiteral("Profile user id is required");
		return response;
	}

	const QByteArray userId = *arguments.input->id;

	// The organizations of a user are his own business
	const imtgql::IGqlContext* requestContextPtr = gqlRequest.GetRequestContext();
	const QByteArray requestUserId = (requestContextPtr != nullptr) ? requestContextPtr->GetUserId() : QByteArray();
	if ((requestUserId.isEmpty() || requestUserId != userId) && !IsSuperuserRequest(gqlRequest)){
		errorMessage = QStringLiteral("Only the superuser can see the organizations of another user");
		SendWarningMessage(0, errorMessage, "CProfileControllerComp");

		return response;
	}

	imtsdl::TElementList<sdl::V1_0::imtauth::CProfileTenantInfo> organizations = CreateOrganizationList(userId, imtgql::GetRequestProductId(gqlRequest));

	// The menu takes a page and asks the server for the rest by name: the client never gets them all
	const auto& input = *arguments.input;
	response.totalCount = SelectOrganizations(
				organizations,
				input.text ? *input.text : QString(),
				input.currentTenantId ? *input.currentTenantId : QByteArray(),
				input.offset ? *input.offset : 0,
				input.count ? *input.count : 0);
	response.organizations = std::move(organizations);

	return response;
}


int CProfileControllerComp::SelectOrganizations(
			imtsdl::TElementList<sdl::V1_0::imtauth::CProfileTenantInfo>& organizations,
			const QString& text,
			const QByteArray& currentTenantId,
			int offset,
			int count)
{
	const QString searchText = text.trimmed();

	imtsdl::TElementList<sdl::V1_0::imtauth::CProfileTenantInfo> matching;
	for (const istd::TNullableValue<sdl::V1_0::imtauth::CProfileTenantInfo>& organization : organizations){
		if (!organization.HasValue()){
			continue;
		}

		const QString name = organization->name ? *organization->name : QString();
		if (!searchText.isEmpty() && !name.contains(searchText, Qt::CaseInsensitive)){
			continue;
		}

		matching << organization;
	}

	auto IsCurrent = [&currentTenantId](const istd::TNullableValue<sdl::V1_0::imtauth::CProfileTenantInfo>& organization){
		return !currentTenantId.isEmpty() && organization->id && *organization->id == currentTenantId;
	};

	std::stable_sort(matching.begin(), matching.end(),
		[&IsCurrent](const istd::TNullableValue<sdl::V1_0::imtauth::CProfileTenantInfo>& first, const istd::TNullableValue<sdl::V1_0::imtauth::CProfileTenantInfo>& second){
			const bool isFirstCurrent = IsCurrent(first);
			const bool isSecondCurrent = IsCurrent(second);
			if (isFirstCurrent != isSecondCurrent){
				return isFirstCurrent;
			}

			const QString firstName = first->name ? *first->name : QString();
			const QString secondName = second->name ? *second->name : QString();

			return firstName.compare(secondName, Qt::CaseInsensitive) < 0;
		});

	const int totalCount = int(matching.size());
	const int first = qBound(0, offset, totalCount);
	const int last = (count > 0) ? qMin(totalCount, first + count) : totalCount;

	organizations.clear();
	for (int index = first; index < last; ++index){
		organizations << matching[index];
	}

	return totalCount;
}


imtsdl::TElementList<sdl::V1_0::imtauth::CProfileTenantInfo> CProfileControllerComp::CreateOrganizationList(
			const QByteArray& userId, const QByteArray& productId) const
{
	imtsdl::TElementList<sdl::V1_0::imtauth::CProfileTenantInfo> organizationList;

	if (!m_tenantManagerCompPtr.IsValid()){
		return organizationList;
	}

	// Only the organizations related to the user are loaded: the cost follows the user, not the system size
	QByteArrayList homeTenantIds;
	QSet<QByteArray> activeMemberTenantIds;
	if (m_membershipManagerCompPtr.IsValid()){
		for (const QByteArray& membershipId : m_membershipManagerCompPtr->GetMembershipsByUser(userId)){
			imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
			if (!membershipPtr.IsValid()){
				continue;
			}

			const QByteArray tenantId = membershipPtr->GetTenantId();
			if (!homeTenantIds.contains(tenantId)){
				homeTenantIds.append(tenantId);
			}
			if (membershipPtr->IsActive()){
				activeMemberTenantIds.insert(tenantId);
			}
		}
	}

	QByteArrayList relatedTenantIds = m_tenantManagerCompPtr->GetOwnedOrCreatedTenantIds(userId);
	for (const QByteArray& tenantId : homeTenantIds){
		if (activeMemberTenantIds.contains(tenantId) && !relatedTenantIds.contains(tenantId)){
			relatedTenantIds.append(tenantId);
		}
	}

	QByteArrayList directTenantIds;

	for (const QByteArray& tenantId : relatedTenantIds){
		imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
		if (!tenantPtr.IsValid() || !tenantPtr->IsActive()){
			continue;
		}

		const bool isOwner = tenantPtr->GetOwnerId() == userId;
		const bool isCreator = tenantPtr->GetCreatorId() == userId;
		const bool isActiveMember = activeMemberTenantIds.contains(tenantId);
		if (!isOwner && !isCreator && !isActiveMember){
			continue;
		}

		directTenantIds.append(tenantId);

		sdl::V1_0::imtauth::CProfileTenantInfo organizationInfo;
		organizationInfo.id = tenantId;
		organizationInfo.name = tenantPtr->GetTenantName();
		organizationInfo.description = tenantPtr->GetTenantDescription();
		organizationInfo.ownerId = tenantPtr->GetOwnerId();
		organizationInfo.isOwner = isOwner;
		organizationInfo.isActive = tenantPtr->IsActive();
		organizationInfo.isDelegated = false;
		organizationInfo.icon = QString::fromLatin1(tenantPtr->GetTenantIcon());
		if (isOwner){
			organizationInfo.role = QStringLiteral("Owner");
		}
		else if (isCreator){
			organizationInfo.role = QStringLiteral("Creator");
		}
		else{
			organizationInfo.role = QStringLiteral("Member");
		}

		organizationList << organizationInfo;
	}

	// Organizations that give the user permissions by their contracts
	if (m_delegatedAccessCompPtr.IsValid()){
		for (const QByteArray& delegatingTenantId : m_delegatedAccessCompPtr->GetDelegatingTenantIds(userId, productId)){
			if (directTenantIds.contains(delegatingTenantId)){
				continue;
			}

			imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(delegatingTenantId);
			if (!tenantPtr.IsValid() || !tenantPtr->IsActive()){
				continue;
			}

			sdl::V1_0::imtauth::CProfileTenantInfo organizationInfo;
			organizationInfo.id = delegatingTenantId;
			organizationInfo.name = tenantPtr->GetTenantName();
			organizationInfo.description = tenantPtr->GetTenantDescription();
			organizationInfo.ownerId = tenantPtr->GetOwnerId();
			organizationInfo.isOwner = false;
			organizationInfo.isActive = true;
			organizationInfo.isDelegated = true;
			organizationInfo.icon = QString::fromLatin1(tenantPtr->GetTenantIcon());
			organizationInfo.role = QStringLiteral("Delegated Member");

			organizationList << organizationInfo;
		}
	}

	return organizationList;
}


sdl::V1_0::imtauth::CSetProfileResponse CProfileControllerComp::OnSetProfile(
			const sdl::V1_0::imtauth::CSetProfileGqlRequest& setProfileRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CSetProfileResponse response;

	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' was not set", "CProfileControllerComp");

		return sdl::V1_0::imtauth::CSetProfileResponse();
	}

	sdl::V1_0::imtauth::SetProfileRequestArguments arguments = setProfileRequest.GetRequestedArguments();
	if (!arguments.input.has_value() || !arguments.input->id || arguments.input->id->isEmpty()){
		errorMessage = QStringLiteral("Profile user id is required");
		return sdl::V1_0::imtauth::CSetProfileResponse();
	}
	const QByteArray id = *arguments.input->id;

	// Only the superuser may change another user's profile.
	const imtgql::IGqlContext* requestContextPtr = gqlRequest.GetRequestContext();
	const QByteArray requestUserId = (requestContextPtr != nullptr) ? requestContextPtr->GetUserId() : QByteArray();
	if ((requestUserId.isEmpty() || requestUserId != id) && !IsSuperuserRequest(gqlRequest)){
		errorMessage = QStringLiteral("Unable to set a profile info. Error: Only the superuser can change the profile of another user");
		SendWarningMessage(0, errorMessage, "CProfileControllerComp");

		return sdl::V1_0::imtauth::CSetProfileResponse();
	}

	imtauth::IUserInfo* userInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userCollectionCompPtr->GetObjectData(id, dataPtr)){
		userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(dataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to set a profile info. Error: User with ID '%1' does not exists").arg(id);
		return sdl::V1_0::imtauth::CSetProfileResponse();
	}

	QString name;
	if (arguments.input->name){
		name = *arguments.input->name;
	}

	QString email;
	if (arguments.input->email){
		email = *arguments.input->email;
	}

	// A new e-mail of the user himself is set only after its code: unproven, it could take the address of somebody else
	const QString currentMailKey = imtauth::UserIdentifiers::CreateMailKey(userInfoPtr->GetMail());
	const QString newMailKey = imtauth::UserIdentifiers::CreateMailKey(email);
	const bool isConfirmationRequired = !newMailKey.isEmpty() && newMailKey != currentMailKey && !IsSuperuserRequest(gqlRequest)
				&& (m_isEmailChangeConfirmationRequiredAttrPtr.IsValid() ? *m_isEmailChangeConfirmationRequiredAttrPtr : true);

	if (isConfirmationRequired){
		if (!m_userVerificationControllerCompPtr.IsValid() || !m_emailChangeCodeSenderCompPtr.IsValid()){
			errorMessage = QStringLiteral("Unable to set a profile info. Error: The new e-mail cannot be confirmed on this server");
			SendErrorMessage(0, QStringLiteral("A change of the e-mail needs 'UserVerificationController' and 'EmailChangeCodeSender'"), "CProfileControllerComp");

			return sdl::V1_0::imtauth::CSetProfileResponse();
		}

		if (email.contains(QRegularExpression(QStringLiteral("\\s"))) || !email.contains('@')){
			errorMessage = QStringLiteral("Unable to set a profile info. Error: The e-mail is invalid");

			return sdl::V1_0::imtauth::CSetProfileResponse();
		}
	}
	else if (!imtauth::UserIdentifiers::IsMailAvailable(*m_userCollectionCompPtr, email, id, errorMessage)){
		// An e-mail names one account, so it can sign in and recover the password
		errorMessage = QStringLiteral("Unable to set a profile info. Error: %1").arg(errorMessage);
		SendWarningMessage(0, errorMessage, "CProfileControllerComp");

		return sdl::V1_0::imtauth::CSetProfileResponse();
	}

	userInfoPtr->SetName(name);
	if (!isConfirmationRequired){
		userInfoPtr->SetMail(email);
	}

	if (!StoreProfile(id, *userInfoPtr, gqlRequest, errorMessage)){
		return sdl::V1_0::imtauth::CSetProfileResponse();
	}

	if (isConfirmationRequired){
		SendEmailChangeCode(id, *userInfoPtr, email);

		response.emailConfirmationRequired = true;
	}

	response.status = true;

	return response;
}


sdl::V1_0::imtauth::CConfirmEmailChangePayload CProfileControllerComp::OnConfirmEmailChange(
			const sdl::V1_0::imtauth::CConfirmEmailChangeGqlRequest& confirmEmailChangeRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CConfirmEmailChangePayload response;
	response.success = false;

	sdl::V1_0::imtauth::ConfirmEmailChangeRequestArguments arguments = confirmEmailChangeRequest.GetRequestedArguments();
	QByteArray id;
	QByteArray code;
	if (arguments.input.has_value()){
		if (arguments.input->id){
			id = *arguments.input->id;
		}
		if (arguments.input->code){
			code = arguments.input->code->toUtf8();
		}
	}

	// Only the user himself confirms his e-mail: the code proves the mailbox, the session proves the account
	const imtgql::IGqlContext* requestContextPtr = gqlRequest.GetRequestContext();
	const QByteArray requestUserId = (requestContextPtr != nullptr) ? requestContextPtr->GetUserId() : QByteArray();
	if (id.isEmpty() || requestUserId != id || !m_userCollectionCompPtr.IsValid() || !m_userVerificationControllerCompPtr.IsValid()){
		response.message = QStringLiteral("Unable to confirm the e-mail. Error: Only the user himself can confirm his e-mail");

		return response;
	}

	const QString invalidCodeMessage = QStringLiteral("The code is wrong or expired. Save the e-mail again to get a new code.");

	const QByteArray pendingKey = QByteArrayLiteral("EmailChange:") + id;

	QVariant pendingValue;
	m_pendingMailsPtr->Find(pendingKey, pendingValue);
	const QString email = pendingValue.toString();

	if (email.isEmpty() || !m_userVerificationControllerCompPtr->ConsumeVerification(QByteArrayLiteral("EmailChange:") + id, code)){
		response.message = invalidCodeMessage;

		return response;
	}

	m_pendingMailsPtr->Remove(pendingKey, email);

	QString errorMessage;
	if (!imtauth::UserIdentifiers::IsMailAvailable(*m_userCollectionCompPtr, email, id, errorMessage)){
		response.message = QStringLiteral("Unable to confirm the e-mail. Error: %1").arg(errorMessage);

		return response;
	}

	imtauth::IUserInfo* userInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userCollectionCompPtr->GetObjectData(id, dataPtr)){
		userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(dataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr){
		response.message = QStringLiteral("Unable to confirm the e-mail. Error: The user cannot be read");

		return response;
	}

	userInfoPtr->SetMail(email);
	if (!StoreProfile(id, *userInfoPtr, gqlRequest, errorMessage)){
		response.message = errorMessage;

		return response;
	}

	response.success = true;

	return response;
}


// private methods

bool CProfileControllerComp::StoreProfile(
			const QByteArray& id,
			imtauth::IUserInfo& userInfo,
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	imtbase::COperationContext operationContext;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		const imtauth::CIdentifiableUserInfo* requestUserPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(gqlContextPtr->GetUserInfo());
		if (requestUserPtr != nullptr){
			imtbase::IOperationContext::IdentifableObjectInfo ownerInfo;
			ownerInfo.id = requestUserPtr->GetObjectUuid();
			ownerInfo.name = requestUserPtr->GetName();
			operationContext.SetOperationOwnerId(ownerInfo);
		}

		imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
		const QByteArray tenantId = imtgql::GetDataTenantId(*gqlContextPtr, tenantType);
		operationContext.SetTenantId(tenantId, tenantType);
	}

	if (m_userChangeGeneratorCompPtr.IsValid()){
		// Read before the changes are generated: the collection refuses the update as a conflict if the user is changed
		// before it is stored, so the changes always describe the revision that the update replaces.
		imtbase::SetUpdateRevisionBase(m_userChangeGeneratorCompPtr.GetPtr(), id, operationContext);

		imtbase::CObjectCollection* changesCollectionPtr = dynamic_cast<imtbase::CObjectCollection*>(operationContext.GetChangesCollection());
		QString changesErrorMessage;
		if (changesCollectionPtr != nullptr && !m_userChangeGeneratorCompPtr->GenerateDocumentChanges("Update", id, &userInfo, *changesCollectionPtr, changesErrorMessage, nullptr)){
			SendWarningMessage(0, QStringLiteral("Unable to generate profile changes for user '%1'. Error: %2").arg(QString::fromUtf8(id), changesErrorMessage));
		}
	}

	if (!m_userCollectionCompPtr->SetObjectData(id, userInfo, istd::IChangeable::CM_WITHOUT_REFS, &operationContext)){
		errorMessage = QStringLiteral("Unable to set a profile info. Error: User collection cannot to update an object with ID '%1'").arg(id);

		return false;
	}

	return true;
}


void CProfileControllerComp::SendEmailChangeCode(const QByteArray& id, const imtauth::IUserInfo& userInfo, const QString& email) const
{
	// An e-mail in use gets the same answer and no code, so the answer does not tell who has it
	QString availabilityMessage;
	if (!imtauth::UserIdentifiers::IsMailAvailable(*m_userCollectionCompPtr, email, id, availabilityMessage)){
		m_pendingMailsPtr->RemoveGroup(QByteArrayLiteral("EmailChange:") + id);

		return;
	}

	imtauth::CUserVerification verification;
	if (!m_userVerificationControllerCompPtr->GenerateVerificationData(QByteArrayLiteral("EmailChange:") + id, &verification)){
		SendWarningMessage(0, QStringLiteral("No e-mail change code for user '%1': the limit of codes is reached, or the code could not be stored").arg(QString::fromUtf8(id)), "CProfileControllerComp");

		return;
	}

	const QByteArray pendingKey = QByteArrayLiteral("EmailChange:") + id;
	m_pendingMailsPtr->Put(pendingKey, pendingKey, email, 0);

	// The code goes to the new address, not to the one stored
	istd::TUniqueInterfacePtr<imtauth::IUserInfo> recipientPtr;
	recipientPtr.MoveCastedPtr(userInfo.CloneMe());
	if (!recipientPtr.IsValid()){
		return;
	}

	recipientPtr->SetMail(email);
	if (!m_emailChangeCodeSenderCompPtr->SendCode(*recipientPtr, verification.GetVerificationCode())){
		SendErrorMessage(0, QStringLiteral("The code for the new e-mail of user '%1' could not be sent").arg(QString::fromUtf8(id)), "CProfileControllerComp");
	}
}


} // namespace imtauthgql
