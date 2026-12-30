// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CUserCollectionControllerComp.h>
#include <imtauthgql/imtauthgql.h>

// Qt includes
#include <QHash>
#include <QSet>

// ACF includes
#include <iprm/CTextParam.h>
#include <iprm/CParamsSet.h>
#include <iqt/iqt.h>

// ImtCore includes
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtauthgql/ReadObjectsById.h>
#include <imtcol/imtcol.h>
#include <imtauth/CollectionSelection.h>
#include <imtauth/PasswordHashUtils.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauth/PasswordPolicyUtils.h>
#include <imtauth/CUserInfo.h>
#include <imtgql/IGqlContext.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtauth/ITenantInvitation.h>
#include <imtauth/UserSessions.h>
#include <imtauth/AuditLog.h>
#include <imtauthgql/AuditLogAccess.h>
#include <imtauthgql/CAssignmentCollector.h>


namespace imtauthgql
{


static const QByteArray s_removeUserPermission = QByteArrayLiteral("/Administration/Users/Edit/Remove");

// protected methods

bool CUserCollectionControllerComp::FillObjectFromRepresentation(
			const sdl::V1_0::imtauth::CUserData& representation,
			istd::IChangeable& object,
			QByteArray& newObjectId,
			bool isAccountStateChangeAllowed,
			const QByteArray& tenantId,
			QString& errorMessage) const
{
	auto userInfoPtr = dynamic_cast<imtauth::CIdentifiableUserInfo*>(&object);
	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	QByteArray productId;
	if (representation.productId){
		productId = *representation.productId;
	}

	QByteArray username;
	if (representation.username){
		username = *representation.username;
	}

	if (username.isEmpty()){
		errorMessage = QT_TR_NOOP("Username can't be empty!");
		SendWarningMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	// The login is unique without regard to case (IEC 62443-4-2 CR 1.4)
	if (!imtauth::UserIdentifiers::IsLoginAvailable(*m_objectCollectionCompPtr, username, newObjectId, errorMessage)){
		SendWarningMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	userInfoPtr->SetId(username);

	QString name;
	if (representation.name){
		name = *representation.name;
	}

	if (name.isEmpty()){
		errorMessage = QStringLiteral("Name cannot be empty");
		return false;
	}

	userInfoPtr->SetName(name);

	imtsdl::TElementList<sdl::V1_0::imtauth::CSystemInfo> systemInfos;
	if (representation.systemInfos){
		systemInfos = *representation.systemInfos;
	}
	if (systemInfos.isEmpty()){
		// User from internal system
		imtauth::IUserInfo::SystemInfo systemInfo;
		userInfoPtr->AddToSystem(systemInfo);
	}
	else{
		for (const istd::TNullableValue<sdl::V1_0::imtauth::CSystemInfo>& sdlSystemInfo : systemInfos){
			QByteArray systemId;
			if (!sdlSystemInfo.HasValue()){
				continue;
			}

			if (sdlSystemInfo->id){
				systemId = *sdlSystemInfo->id;
			}
			QString systemName;
			if (sdlSystemInfo->name){
				systemName = *sdlSystemInfo->name;
			}
			bool enabled = false;
			if (sdlSystemInfo->enabled){
				enabled = *sdlSystemInfo->enabled;
			}

			imtauth::IUserInfo::SystemInfo systemInfo;
			systemInfo.systemId = systemId;
			systemInfo.systemName = systemName;
			systemInfo.enabled = enabled;

			userInfoPtr->AddToSystem(systemInfo);
		}
	}

	QString mail;
	if (representation.email){
		mail = *representation.email;
	}

	// An e-mail names one account, so it can sign in and recover the password
	if (!imtauth::UserIdentifiers::IsMailAvailable(*m_objectCollectionCompPtr, mail, newObjectId, errorMessage)){
		SendWarningMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	userInfoPtr->SetMail(mail);

	if (representation.enabled && isAccountStateChangeAllowed){
		userInfoPtr->SetEnabled(*representation.enabled);
	}

	imtauth::ITenantEntityBindingManager* bindingManagerPtr = m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr;
	SetRolesInTenant(*userInfoPtr, productId, CAssignmentCollector::GetDirectIds(representation.roles), tenantId, bindingManagerPtr);

	const QByteArrayList groupIds = CAssignmentCollector::GetDirectIds(representation.groups);
	for (const QByteArray& groupId : groupIds){
		if (!groupId.isEmpty()){
			userInfoPtr->AddToGroup(groupId);
		}
	}

	return true;
}


// reimplemented (sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase)

sdl::V1_0::imtbase::CVisualStatus CUserCollectionControllerComp::OnGetObjectVisualStatus(
			const sdl::V1_0::imtbase::CGetObjectVisualStatusGqlRequest& getObjectVisualStatusRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CVisualStatus response = BaseClass::OnGetObjectVisualStatus(getObjectVisualStatusRequest, gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		return sdl::V1_0::imtbase::CVisualStatus();
	}

	if (!response.text.has_value()){
		Q_ASSERT(false);
		return response;
	}

	response.text = CreateVisualStatusText(
				m_translationManagerCompPtr.GetPtr(),
				getObjectVisualStatusRequest.GetRequestContext(),
				QT_TR_NOOP("Users"),
				"imtauthgql::CUserCollectionControllerComp",
				*response.text);

	return response;
}


sdl::V1_0::imtbase::CGetElementMetaInfoPayload CUserCollectionControllerComp::OnGetElementMetaInfo(
			const sdl::V1_0::imtbase::CGetElementMetaInfoGqlRequest& getElementMetaInfoRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetElementMetaInfoPayload response;
	sdl::V1_0::imtbase::GetElementMetaInfoRequestArguments arguments = getElementMetaInfoRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->elementId){
		objectId = *arguments.input->elementId;
	}

	QByteArray productId = gqlRequest.GetHeader("productid");

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		errorMessage = QStringLiteral("Unable to get element meta info for user '%1'. Error: User does not exists").arg(objectId);
		return response;
	}

	auto userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	if (userInfoPtr == nullptr){
		Q_ASSERT(false);
		return response;
	}

	sdl::V1_0::imtbase::CElementMetaInfo elementMetaInfo;

	imtsdl::TElementList<sdl::V1_0::imtbase::CParameter> infoParams;

	sdl::V1_0::imtbase::CParameter statusParameter;
	statusParameter.id = QByteArrayLiteral("Status");
	statusParameter.typeId = QByteArrayLiteral("Text");
	statusParameter.name = QStringLiteral("Status");
	statusParameter.data = userInfoPtr->IsEnabled() ? QStringLiteral("Active") : QStringLiteral("Disabled");
	infoParams << statusParameter;

	QStringList sourceNames;
	for (const imtauth::IUserInfo::SystemInfo& systemInfo: userInfoPtr->GetSystemInfos()){
		sourceNames << (systemInfo.systemName.isEmpty() ? QStringLiteral("Internal") : systemInfo.systemName);
	}

	sdl::V1_0::imtbase::CParameter sourceParameter;
	sourceParameter.id = QByteArrayLiteral("Source");
	sourceParameter.typeId = QByteArrayLiteral("Text");
	sourceParameter.name = QStringLiteral("Source");
	sourceParameter.data = sourceNames.isEmpty() ? QStringLiteral("Internal") : sourceNames.join(QStringLiteral(", "));
	infoParams << sourceParameter;

	if (m_roleInfoProviderCompPtr.IsValid()){
		sdl::V1_0::imtbase::CParameter roleParameter;
		roleParameter.id = QByteArrayLiteral("Roles");
		roleParameter.typeId = QByteArrayLiteral("TextList");
		roleParameter.name = QStringLiteral("Roles");

		imtauth::IUserInfo::RoleIds rolesIds = userInfoPtr->GetRoles(productId);
		if (rolesIds.isEmpty()){
			roleParameter.data = QStringLiteral("No roles");
		}
		else{
			QString roleData;
			for (const QByteArray& productRoleId: rolesIds){
				imtauth::IRoleUniquePtr roleInfoPtr = m_roleInfoProviderCompPtr->GetRole(productRoleId);
				if (roleInfoPtr.IsValid()){
					QString roleName = roleInfoPtr->GetRoleName();
					QByteArray roleProductId = roleInfoPtr->GetProductId();
					roleData += roleName + " (" + roleProductId + ")\n";
				}
			}
			roleParameter.data = roleData;
		}

		infoParams << roleParameter;
	}

	if (m_userGroupInfoProviderCompPtr.IsValid()){
		sdl::V1_0::imtbase::CParameter groupParameter;
		groupParameter.id = QByteArrayLiteral("Groups");
		groupParameter.typeId = QByteArrayLiteral("TextList");
		groupParameter.name = QStringLiteral("Groups");

		QByteArrayList groupIds = userInfoPtr->GetGroups();
		if (groupIds.isEmpty()){
			groupParameter.data = QStringLiteral("No groups");
		}
		else{
			QString groupData;
			for (const QByteArray& groupId : groupIds){
				imtauth::IUserGroupInfoSharedPtr userGroupInfoPtr = m_userGroupInfoProviderCompPtr->GetUserGroup(groupId);
				if (userGroupInfoPtr.IsValid()){
					QString groupName = userGroupInfoPtr->GetName();
					groupData += groupName + "\n";
				}
			}
			groupParameter.data = groupData;
		}
		infoParams << groupParameter;
	}

	elementMetaInfo.infoParams = infoParams;
	response.elementMetaInfo = elementMetaInfo;

	return response;
}


// reimplemented (sdl::V1_0::imtauth::CUserCollectionControllerCompBase)

bool CUserCollectionControllerComp::CreateRepresentationFromObject(
	const imtbase::IObjectCollectionIterator& objectCollectionIterator,
	const sdl::V1_0::imtauth::CUsersListGqlRequest& usersListRequest,
	sdl::V1_0::imtauth::CUserItemData& representationObject,
	QString& errorMessage) const
{
	QByteArray objectId = objectCollectionIterator.GetObjectId();

	const imtauth::IUserInfo* contextUserInfoPtr = nullptr;
	const imtgql::IGqlContext* gqlContextPtr = usersListRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		contextUserInfoPtr = gqlContextPtr->GetUserInfo();
	}

	if (contextUserInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object '%1'. Error: GraphQL context is invalid").arg(objectId);
		SendErrorMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtauth::UsersListRequestArguments arguments = usersListRequest.GetRequestedArguments();

	QByteArray productId;
	if (arguments.input->productId){
		productId = *arguments.input->productId;
	}

	const imtauth::IUserInfo* userInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr userDataPtr;
	if (objectCollectionIterator.GetObjectData(userDataPtr)){
		userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(userDataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object '%1'").arg(objectId);
		SendErrorMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	if (!contextUserInfoPtr->IsAdmin() && userInfoPtr->IsAdmin()){
		errorMessage = QStringLiteral("Unable to create representation from object 'su'. Error: User '%1' permission denied").arg(contextUserInfoPtr->GetId());
		SendErrorMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtauth::UsersListRequestInfo requestInfo = usersListRequest.GetRequestInfo();

	if (requestInfo.items.isIdRequested){
		representationObject.id = QByteArray(objectId);
	}

	if (requestInfo.items.isTypeIdRequested){
		representationObject.typeId = objectCollectionIterator.GetObjectTypeId();
	}

	if (requestInfo.items.isUserIdRequested){
		representationObject.userId = QByteArray(userInfoPtr->GetId());
	}

	if (requestInfo.items.isNameRequested){
		representationObject.name = QString(userInfoPtr->GetName());
	}

	if (requestInfo.items.isDescriptionRequested){
		representationObject.description = QString(userInfoPtr->GetDescription());
	}

	if (requestInfo.items.isMailRequested){
		representationObject.mail = QString(userInfoPtr->GetMail());
	}

	if (requestInfo.items.isEnabledRequested){
		representationObject.enabled = bool(userInfoPtr->IsEnabled());
	}

	if (requestInfo.items.isSystemIdRequested){
		QByteArrayList systemIdList;
		imtauth::IUserInfo::SystemInfoList systemInfoList = userInfoPtr->GetSystemInfos();
		for (imtauth::IUserInfo::SystemInfo& systemInfo : systemInfoList){
			systemIdList << systemInfo.systemId;
		}

		representationObject.systemId = QByteArray(systemIdList.join(';'));
	}

	if (requestInfo.items.isSystemNameRequested){
		QStringList systemNameList;
		imtauth::IUserInfo::SystemInfoList systemInfoList = userInfoPtr->GetSystemInfos();
		for (imtauth::IUserInfo::SystemInfo& systemInfo : systemInfoList){
			if (systemInfo.systemName.isEmpty()){
				systemNameList << QT_TR_NOOP("Internal");
			}
			else{
				systemNameList << systemInfo.systemName;
			}
		}

		representationObject.systemName = QString(systemNameList.join(';'));
	}

	if (requestInfo.items.isRolesRequested){
		QByteArrayList resultList;
		if (m_roleInfoProviderCompPtr.IsValid()){
			for (const QByteArray& roleId: userInfoPtr->GetRoles(productId)){
				imtauth::IRoleUniquePtr roleInfoPtr = m_roleInfoProviderCompPtr->GetRole(roleId);
				if (roleInfoPtr.IsValid()){
					QString roleName = roleInfoPtr->GetRoleName();
					QString roleDescription = roleInfoPtr->GetRoleDescription();

					QString result = roleName;
					if (!roleDescription.isEmpty()){
						result += " (" + roleDescription + ")";
					}
					resultList << result.toUtf8();
				}
			}
		}

		representationObject.roles = QByteArray(resultList.join(';'));
	}

	if (requestInfo.items.isGroupsRequested){
		QByteArrayList resultList;
		if (m_userGroupInfoProviderCompPtr.IsValid()){
			for (const QByteArray& groupId: userInfoPtr->GetGroups()){
				imtauth::IUserGroupInfoSharedPtr userGroupInfoPtr = m_userGroupInfoProviderCompPtr->GetUserGroup(groupId);
				if (userGroupInfoPtr.IsValid()){
					QString groupName = userGroupInfoPtr->GetName();
					QString groupDescription = userGroupInfoPtr->GetDescription();

					QString result = groupName;
					if (!groupDescription.isEmpty()){
						result += " (" + groupDescription + ")";
					}

					resultList << result.toUtf8();
				}
			}
		}
		representationObject.groups = QByteArray(resultList.join(';'));
	}

	if (requestInfo.items.isLastConnectionRequested){
		representationObject.lastConnection = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "LastConnection"));
	}

	if (requestInfo.items.isAddedRequested){
		representationObject.added = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "Added"));
	}

	if (requestInfo.items.isLastModifiedRequested){
		representationObject.lastModified = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "LastModified"));
	}

	return true;
}


istd::IChangeableUniquePtr CUserCollectionControllerComp::CreateObjectFromRepresentation(
	const sdl::V1_0::imtauth::CUserData& userDataRepresentation,
	QByteArray& newObjectId,
	QString& errorMessage) const
{
	if (!m_userInfoFactCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserFactory' was not set", "CUserCollectionControllerComp");
		return nullptr;
	}

	if (!m_hashCalculatorCompPtr.IsValid() && !m_passwordHasherCompPtr.IsValid()){
		Q_ASSERT_X(false, "Neither 'PasswordHasher' nor 'HashCalculator' was set", "CUserCollectionControllerComp");
		return nullptr;
	}

	imtauth::IUserInfoUniquePtr userInstancePtr = m_userInfoFactCompPtr.CreateInstance();
	if (!userInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create user instance. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CUserCollectionControllerComp");

		return nullptr;
	}

	auto userInfoPtr = dynamic_cast<imtauth::CIdentifiableUserInfo*>(userInstancePtr.GetPtr());
	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast user instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CUserCollectionControllerComp");

		return nullptr;
	}

	if (userDataRepresentation.id){
		newObjectId = *userDataRepresentation.id;
	}
	if (newObjectId.isEmpty()){
		newObjectId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}
	userInfoPtr->SetObjectUuid(newObjectId);

	// The account state of the new object is validated against the caller in CreateObjectFromRequest.
	if (!FillObjectFromRepresentation(userDataRepresentation, *userInfoPtr, newObjectId, true, QByteArray(), errorMessage)){
		return nullptr;
	}

	for (imtauth::IUserInfo::SystemInfo& systemInfo : userInfoPtr->GetSystemInfos()){
		if (systemInfo.enabled && systemInfo.systemId.isEmpty()){
			QString password;
			if (userDataRepresentation.password){
				password = *userDataRepresentation.password;
			}

			if (password.isEmpty()){
				errorMessage = QStringLiteral("Password cannot be empty");
				return nullptr;
			}

			const QByteArray login = *userDataRepresentation.username;
			QStringList violatedRuleIds;
			if (!imtauth::CheckNewPassword(m_passwordPolicyCompPtr.GetPtr(), *userInfoPtr, login, password, violatedRuleIds)){
				errorMessage = QStringLiteral("The password does not fulfill the password policy (%1)").arg(violatedRuleIds.join(", "));
				return nullptr;
			}

			const QByteArray passwordHash = imtauth::CreatePasswordHash(m_passwordHasherCompPtr.GetPtr(), m_hashCalculatorCompPtr.GetPtr(), login, password.toUtf8());
			if (passwordHash.isEmpty()){
				errorMessage = QStringLiteral("The password could not be hashed");
				return nullptr;
			}

			imtauth::StoreAssignedPasswordHash(*userInfoPtr, passwordHash, m_passwordPolicyCompPtr.GetPtr());

			break;
		}
	}

	return userInstancePtr;
}


bool CUserCollectionControllerComp::CreateRepresentationFromObject(
	const istd::IChangeable& data,
	const sdl::V1_0::imtauth::CUserItemGqlRequest& userItemRequest,
	sdl::V1_0::imtauth::CUserData& representationPayload,
	QString& errorMessage) const
{
	auto userInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(&data);
	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtauth::UserItemRequestArguments arguments = userItemRequest.GetRequestedArguments();
	QByteArray productId;
	if (arguments.input->productId){
		productId = *arguments.input->productId;
	}
	
	QByteArray objectId = userInfoPtr->GetObjectUuid();
	representationPayload.id = QByteArray(objectId);

	representationPayload.productId = QByteArray(productId);

	QByteArray userName = userInfoPtr->GetId();
	representationPayload.username = QByteArray(userName);

	QString name = userInfoPtr->GetName();
	representationPayload.name = QString(name);

	// The password hash is never sent to a client

	QString mail = userInfoPtr->GetMail();
	representationPayload.email = QString(mail);

	representationPayload.enabled = bool(userInfoPtr->IsEnabled());

	QByteArrayList roleList = userInfoPtr->GetRoles(productId);
	std::sort(roleList.begin(), roleList.end());

	CAssignmentCollector collector;
	const imtgql::IGqlContext* gqlContextPtr = userItemRequest.GetRequestContext();
	if (gqlContextPtr != nullptr && m_bindingManagerCompPtr.IsValid()){
		collector.SetTenantScope(m_bindingManagerCompPtr.GetPtr(), gqlContextPtr->GetTenantId());
	}
	collector.CollectUser(*userInfoPtr, roleList, roleList, productId);
	collector.FillUser(representationPayload);

	imtsdl::TElementList<sdl::V1_0::imtauth::CSystemInfo> list;
	imtauth::IUserInfo::SystemInfoList systemInfoList = userInfoPtr->GetSystemInfos();
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : systemInfoList){
		sdl::V1_0::imtauth::CSystemInfo info;

		info.id = QByteArray(systemInfo.systemId);

		if (systemInfo.systemId.isEmpty()){
			info.name = QStringLiteral("Internal");
		}
		else{
			info.name = QString(systemInfo.systemName);
		}

		info.enabled = bool(systemInfo.enabled);

		list << info;
	}
	representationPayload.systemInfos = std::move(list);

	return true;
}


bool CUserCollectionControllerComp::UpdateObjectFromRepresentationRequest(
			const imtgql::CGqlRequest& rawGqlRequest,
			const sdl::V1_0::imtauth::CUserUpdateGqlRequest& userUpdateRequest,
			istd::IChangeable& object,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::UserUpdateRequestArguments arguments =userUpdateRequest.GetRequestedArguments();
	if (!arguments.input->item.has_value()){
		I_CRITICAL();
		return false;
	}
	
	sdl::V1_0::imtauth::CUserData userData = *arguments.input->item;

	auto userInfoPtr = dynamic_cast<imtauth::CIdentifiableUserInfo*>(&object);
	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast user instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CUserCollectionControllerComp");

		return false;
	}

	QByteArray objectId = userInfoPtr->GetObjectUuid();

	const istd::IChangeableUniquePtr previousPtr = userInfoPtr->CloneMe();
	const imtauth::IUserInfo* previousUserPtr = dynamic_cast<const imtauth::IUserInfo*>(previousPtr.GetPtr());
	if (previousUserPtr == nullptr){
		errorMessage = QStringLiteral("Unable to copy the user");

		return false;
	}

	// Within an organization only its roles and groups are edited, as its user editor shows only these
	const QByteArray tenantId = rawGqlRequest.GetRequestContext() != nullptr ? rawGqlRequest.GetRequestContext()->GetTenantId() : QByteArray();
	imtauth::ITenantEntityBindingManager* bindingManagerPtr = m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr;

	const QByteArrayList groupIds = userInfoPtr->GetGroups();
	const QSet<QByteArray> editableGroupIds = SelectEditableInTenant(bindingManagerPtr, tenantId, QByteArrayLiteral("UserGroups"), groupIds);
	for (const QByteArray& groupId : groupIds){
		if (!groupId.isEmpty() && editableGroupIds.contains(groupId)){
			userInfoPtr->RemoveFromGroup(groupId);
		}
	}

	imtauth::IUserInfo::SystemInfoList systemList = userInfoPtr->GetSystemInfos();
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : systemList){
		userInfoPtr->RemoveFromSystem(systemInfo.systemId);
	}

	if (!FillObjectFromRepresentation(userData, object, objectId, IsSuperuserRequest(rawGqlRequest), tenantId, errorMessage)){
		return false;
	}

	return CheckUserGrants(rawGqlRequest, objectId, previousUserPtr, *userInfoPtr, errorMessage);
}


istd::IChangeableUniquePtr CUserCollectionControllerComp::CreateObjectFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	istd::IChangeableUniquePtr objectPtr = BaseClass::CreateObjectFromRequest(gqlRequest, newObjectId, errorMessage);

	// Only the superuser may create a disabled account; for anyone else the requested state is ignored.
	auto userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(objectPtr.GetPtr());
	if ((userInfoPtr != nullptr) && !userInfoPtr->IsEnabled() && !IsSuperuserRequest(gqlRequest)){
		userInfoPtr->SetEnabled(true);
	}

	if (userInfoPtr != nullptr){
		const sdl::V1_0::imtauth::CUserAddGqlRequest userAddRequest(gqlRequest, false);
		const sdl::V1_0::imtauth::UserAddRequestArguments& arguments = userAddRequest.GetRequestedArguments();
		const bool isMember = !arguments.input.HasValue() || arguments.input->membership.value_or(true);

		const QByteArray contextProductId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetProductId() : QByteArray();
		if (!CheckOtherProductsUnchanged(gqlRequest.GetRequestContext(), nullptr, *userInfoPtr, errorMessage)
					|| !CheckAddedRolesOfProducts(m_roleInfoProviderCompPtr.GetPtr(), nullptr, *userInfoPtr, errorMessage)
					|| !CheckGrantedPermissions(gqlRequest.GetRequestContext(), QByteArrayList(), userInfoPtr->GetPermissions(contextProductId), errorMessage, isMember)){
			return nullptr;
		}

		// Without the membership the user gets only what the caller holds, wherever the role or the group belongs
		imtauth::ITenantEntityBindingManager* bindingManagerPtr = m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr;
		if (		isMember
					&& !CheckAssignmentsOfOrganization(
								gqlRequest.GetRequestContext(),
								bindingManagerPtr,
								nullptr,
								*userInfoPtr,
								errorMessage)){
			return nullptr;
		}

		if (!isMember && !CheckExternalUserGroups(gqlRequest.GetRequestContext(), userInfoPtr->GetGroups(), errorMessage)){
			return nullptr;
		}

		// Set after the password was stored, which clears the flag; an account of an external system has no password here
		if (		arguments.input.HasValue()
					&& arguments.input->mustChangePassword.value_or(false)
					&& !userInfoPtr->GetPasswordHash().isEmpty()){
			userInfoPtr->SetMustChangePassword(true);
		}
	}

	return objectPtr;
}


// reimplemented (imtservergql::CObjectCollectionControllerCompBase)

istd::IChangeableUniquePtr CUserCollectionControllerComp::CreateAdaptedObjectData(
			const QByteArray& objectId,
			const istd::IChangeable& object,
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	istd::IChangeableUniquePtr baseAdaptedPtr = BaseClass::CreateAdaptedObjectData(objectId, object, gqlRequest, errorMessage);

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return baseAdaptedPtr;
	}

	QByteArray currentTenantId = gqlContextPtr->GetTenantId();
	QByteArray currentProductId = gqlContextPtr->GetProductId();

	// Delegate to the shared tenant adaptation logic (also used by profile).
	imtauth::ITenantEntityBindingManager* bindingPtr = m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr;
	imtauth::IDelegatedAccess* delegatedPtr = m_delegatedAccessCompPtr.IsValid() ? m_delegatedAccessCompPtr.GetPtr() : nullptr;

	istd::IChangeableUniquePtr userPtr;
	if (currentProductId.isEmpty()){
		// Invalid result means the stored object needs no tenant filtering.
		userPtr = AdaptUserForTenant(
					objectId,
					object,
					currentTenantId,
					currentProductId,
					bindingPtr,
					delegatedPtr);
	}
	else{
		// A product server trusts the permissions handed out with the user: only a complete read gives them
		const TenantUserSources sources{
			m_objectCollectionCompPtr.GetPtr(),
			m_roleCollectionCompPtr.GetPtr(),
			m_userGroupCollectionCompPtr.GetPtr(),
			bindingPtr,
			delegatedPtr
		};

		if (ComputeTenantUser(sources, objectId, currentTenantId, currentProductId, userPtr, errorMessage) == imtservergql::CAuthorizationSnapshot::RS_ABSENT){
			errorMessage = QStringLiteral("The user '%1' does not exist.").arg(QString::fromUtf8(objectId));
		}
		if (!userPtr.IsValid()){
			return userPtr;
		}
	}

	// Only the server of a product writes the user back, so only it gets the password data
	if (GetRequestServerProductId(gqlRequest).isEmpty()){
		if (!userPtr.IsValid()){
			userPtr = object.CloneMe();
		}
		imtauth::IUserInfo* userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(userPtr.GetPtr());
		if (userInfoPtr == nullptr){
			errorMessage = QStringLiteral("The user '%1' could not be copied.").arg(QString::fromUtf8(objectId));
			return istd::IChangeableUniquePtr();
		}
		RemovePasswordData(*userInfoPtr);
	}

	return userPtr;
}


// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)

bool CUserCollectionControllerComp::CheckObjectAccess(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArrayList& objectIds,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			QString& errorMessage) const
{
	// Only viewing: a change of the own account follows the rules of the organization
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (		accessLevel == imtauth::IDocumentShareInfo::DAL_VIEW &&
				gqlContextPtr != nullptr &&
				!gqlContextPtr->GetUserId().isEmpty() &&
				!objectIds.isEmpty() &&
				objectIds.count(gqlContextPtr->GetUserId()) == objectIds.size()){
		return true;
	}

	return BaseClass::CheckObjectAccess(gqlRequest, objectIds, accessLevel, errorMessage);
}


bool CUserCollectionControllerComp::CheckObjectData(const imtgql::CGqlRequest& gqlRequest, const QByteArray& objectId, const istd::IChangeable& object, QString& errorMessage) const
{
	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(&object);
	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Invalid user data");

		return false;
	}

	imtbase::IObjectCollection::DataPtr storedDataPtr;
	const imtauth::IUserInfo* storedUserPtr = nullptr;
	if (!objectId.isEmpty()){
		storedUserPtr = m_objectCollectionCompPtr->GetObjectData(objectId, storedDataPtr) ? dynamic_cast<const imtauth::IUserInfo*>(storedDataPtr.GetPtr()) : nullptr;
		if (storedUserPtr == nullptr){
			errorMessage = QStringLiteral("Unable to read the user '%1'").arg(QString::fromUtf8(objectId));

			return false;
		}
	}

	return CheckUserGrants(gqlRequest, objectId, storedUserPtr, *userInfoPtr, errorMessage);
}


bool CUserCollectionControllerComp::CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	QByteArray requestOwnerId;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		requestOwnerId = gqlContextPtr->GetUserId();
	}

	QByteArray requestedUserId;
	QByteArray commandId = gqlRequest.GetCommandId();
	if (commandId == sdl::V1_0::imtauth::CUserItemGqlRequest::GetCommandId()){
		sdl::V1_0::imtauth::CUserItemGqlRequest userItemGqlRequest(gqlRequest, false);
		if (userItemGqlRequest.IsValid()){
			sdl::V1_0::imtauth::UserItemRequestArguments arguments = userItemGqlRequest.GetRequestedArguments();
			if (arguments.input.HasValue()){
				if (arguments.input->id.HasValue()){
					requestedUserId = *arguments.input->id;
				}
			}
		}
	}
	else if (commandId == sdl::V1_0::imtbase::CGetObjectDataGqlRequest::GetCommandId()){
		requestedUserId = ExtractObjectIdFromGetObjectDataGqlRequest(gqlRequest);
	}
	else if (commandId == sdl::V1_0::imtbase::CGetObjectTypeIdGqlRequest::GetCommandId()){
		requestedUserId = ExtractObjectIdFromGetObjectTypeIdGqlRequest(gqlRequest);
	}

	if (!requestOwnerId.isEmpty() && requestOwnerId == requestedUserId){
		return true;
	}

	if (!CheckAdministeredProducts(gqlRequest, errorMessage)){
		return false;
	}

	return BaseClass::CheckPermissions(gqlRequest, errorMessage);
}


QJsonObject CUserCollectionControllerComp::InsertObject(
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	const sdl::V1_0::imtauth::CUserAddGqlRequest userAddRequest(gqlRequest, false);
	const sdl::V1_0::imtauth::UserAddRequestArguments& arguments = userAddRequest.GetRequestedArguments();

	QJsonObject result = BaseClass::InsertObject(gqlRequest, errorMessage);
	if (result.isEmpty()){
		// Another request may have taken the login or the e-mail after they were checked: the storage refuses the user then
		// without the reason. A caller who may not add users does not learn it either
		QString takenError;
		if (arguments.input.HasValue() && arguments.input->item && CheckPermissions(gqlRequest, takenError)){
			const QByteArray userId = arguments.input->id.value_or(QByteArray());
			const bool isAvailable = imtauth::UserIdentifiers::IsLoginAvailable(*m_objectCollectionCompPtr, arguments.input->item->username.value_or(QByteArray()), userId, takenError)
						&& imtauth::UserIdentifiers::IsMailAvailable(*m_objectCollectionCompPtr, arguments.input->item->email.value_or(QString()), userId, takenError);
			if (!isAvailable){
				errorMessage = takenError;
			}
		}

		return result;
	}

	if (!m_membershipManagerCompPtr.IsValid()){
		return result;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return result;
	}

	QByteArray tenantId = gqlContextPtr->GetTenantId();
	if (tenantId.isEmpty()){
		return result;
	}

	if (arguments.input.HasValue() && !arguments.input->membership.value_or(true)){
		return result;
	}

	QJsonObject dataObj = result.value("data").toObject();
	QByteArray newUserId = dataObj.value("id").toString().toUtf8();
	if (newUserId.isEmpty()){
		return result;
	}

	QByteArray membershipId = m_membershipManagerCompPtr->AddMembership(newUserId, tenantId);
	if (membershipId.isEmpty()){
		SendWarningMessage(0, QStringLiteral("Auto-membership creation failed for user '%1' in tenant '%2'").arg(QString::fromUtf8(newUserId), QString::fromUtf8(tenantId)), "CUserCollectionControllerComp");
	}
	else{
		WriteApplicationAuditMessage(m_auditLogCompPtr.IsValid() ? m_auditLogCompPtr.GetPtr() : nullptr, gqlRequest, tenantId, imtauth::ApplicationAuditEvents::s_memberAdded, newUserId);
	}

	return result;
}


// reimplemented (imtservergql::CObjectCollectionControllerCompBase)
bool CUserCollectionControllerComp::OnBeforeRemoveElements(const QByteArrayList& elementIds, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	const QSet<QByteArray> uniqueIds(elementIds.cbegin(), elementIds.cend());
	const auto usersById = ReadObjectsById(*m_objectCollectionCompPtr, uniqueIds.values());

	// The users the organization created may be removed: read at once, only the first other one is checked by itself
	const QByteArray contextTenantId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetTenantId() : QByteArray();
	QSet<QByteArray> createdUserIds;
	if (!contextTenantId.isEmpty() && m_bindingManagerCompPtr.IsValid()){
		m_bindingManagerCompPtr->FindBoundEntityIds(contextTenantId, s_createdUsersEntityType, elementIds, createdUserIds);
	}

	for (const QByteArray& userId : elementIds){
		const imtbase::IObjectCollection::DataPtr dataPtr = usersById.value(userId);
		const imtauth::IUserInfo* userPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
		if (userPtr == nullptr){
			errorMessage = QStringLiteral("Unable to read the user '%1'").arg(QString::fromUtf8(userId));

			return false;
		}

		if (!createdUserIds.contains(userId)
					&& !CheckSharedUserChange(gqlRequest.GetRequestContext(), m_bindingManagerCompPtr.GetPtr(), userId, *userPtr, s_removeUserPermission, errorMessage)){
			return false;
		}
	}

	if (m_tenantManagerCompPtr.IsValid()){
		for (const QByteArray& userId : elementIds){
			// An organization that cannot be read may be owned by the user: it would be left with a removed owner
			bool isRead = false;
			const QByteArrayList tenantIds = m_tenantManagerCompPtr->GetOwnedOrCreatedTenantIds(userId, &isRead);
			if (!isRead){
				errorMessage = QStringLiteral("The organizations of user '%1' could not be read. Try again.").arg(QString::fromUtf8(userId));
				return false;
			}

			for (const QByteArray& tenantId : tenantIds){
				imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
				if (!tenantPtr.IsValid()){
					errorMessage = QStringLiteral("The organizations of user '%1' could not be read. Try again.").arg(QString::fromUtf8(userId));
					return false;
				}
				if (tenantPtr->GetOwnerId() == userId){
					errorMessage = QStringLiteral("Cannot delete user '%1' who owns tenant '%2'. Transfer ownership first.")
						.arg(QString::fromUtf8(userId), QString::fromUtf8(tenantId));
					return false;
				}
			}
		}
	}

	if (!BaseClass::OnBeforeRemoveElements(elementIds, gqlRequest, errorMessage)){
		return false;
	}

	// The invitations the user sent go before the user, after every check: an invitation is accepted without a look at its inviter.
	// All users are read before anything is removed, so a failed read leaves every user as it was.
	if (m_invitationCollectionCompPtr.IsValid()){
		QHash<QByteArray, QByteArrayList> candidateIdsByUser;
		QSet<QByteArray> failedSelections;
		QSet<QByteArray> candidateIds;
		for (const QByteArray& userId : elementIds){
			if (candidateIdsByUser.contains(userId)){
				continue;
			}

			bool isRead = false;
			const QByteArrayList candidates = imtauth::CollectionSelection::SelectIds(
						*m_invitationCollectionCompPtr, imtauth::CollectionSelection::ColumnEquals("InvitedByUserId", userId), QByteArrayList(), &isRead);
			candidateIdsByUser.insert(userId, candidates);
			candidateIds.unite(QSet<QByteArray>(candidates.cbegin(), candidates.cend()));
			if (!isRead){
				failedSelections.insert(userId);
			}
		}

		const auto invitationsById = ReadObjectsById(*m_invitationCollectionCompPtr, candidateIds.values());

		QByteArrayList sentIds;
		QSet<QByteArray> includedIds;
		for (const QByteArray& userId : elementIds){
			bool isRead = !failedSelections.contains(userId);
			for (const QByteArray& invitationId : candidateIdsByUser.value(userId)){
				const imtbase::IObjectCollection::DataPtr dataPtr = invitationsById.value(invitationId);
				const auto* invitationPtr = dynamic_cast<const imtauth::ITenantInvitation*>(dataPtr.GetPtr());
				if (invitationPtr == nullptr){
					isRead = false;
				}
				else if (invitationPtr->GetInvitedByUserId() == userId && !includedIds.contains(invitationId)){
					includedIds.insert(invitationId);
					sentIds.append(invitationId);
				}
			}

			if (!isRead){
				errorMessage = QStringLiteral("The invitations user '%1' sent could not be read. Try again.").arg(QString::fromUtf8(userId));
				return false;
			}
		}

		if (!sentIds.isEmpty() && !m_invitationCollectionCompPtr->RemoveElements(sentIds)){
			errorMessage = QStringLiteral("The invitations the users sent could not be removed. Try again.");
			return false;
		}
	}

	return true;
}

void CUserCollectionControllerComp::OnAfterRemoveElements(const QByteArrayList& elementIds, const ::imtgql::CGqlRequest& gqlRequest) const
{
	// What is left of a removed user grants nothing: a session or token is accepted only for an existing user, and the invitations
	// the user sent were removed before; still a leftover must not go unnoticed
	const auto reportLeftover = [this](const QByteArray& userId, const QString& leftover){
		SendErrorMessage(0, QStringLiteral("The %1 of the removed user '%2' could not be removed").arg(leftover, QString::fromUtf8(userId)), "CUserCollectionControllerComp");
	};

	QHash<QByteArray, QByteArrayList> invitationIdsByUser;
	if (m_invitationCollectionCompPtr.IsValid()){
		// Keep the SQL expression bounded for large selections; read matching rows directly, not one query per row.
		constexpr qsizetype usersPerBatch = 128;
		const QSet<QByteArray> requestedIds(elementIds.cbegin(), elementIds.cend());
		const QList<QByteArray> userIds = requestedIds.values();
		for (qsizetype offset = 0; offset < userIds.size(); offset += usersPerBatch){
			QSet<QByteArray> batchIds;
			imtauth::CollectionSelection::FilterExpression expression;
			expression.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;

			const qsizetype end = qMin(offset + usersPerBatch, userIds.size());
			for (qsizetype i = offset; i < end; ++i){
				const QByteArray& userId = userIds[i];
				// These columns store UUIDs. A malformed ID cannot match and must not reach a UUID comparison.
				if (!imtbase::isValidUuid(userId)){
					continue;
				}

				batchIds.insert(userId);
				const QString filterValue = QString::fromUtf8(userId);
				expression.fieldFilters <<
							imtauth::CollectionSelection::FieldFilter("UserId", filterValue) <<
							imtauth::CollectionSelection::FieldFilter("InvitedByUserId", filterValue) <<
							imtauth::CollectionSelection::FieldFilter("RevokedByUserId", filterValue);
			}

			if (batchIds.isEmpty()){
				continue;
			}

			imtbase::CComplexCollectionFilter filter;
			filter.SetFilterExpression(expression);

			iprm::CParamsSet filterParams;
			filterParams.SetEditableParameter("ComplexFilter", &filter);

			istd::TUniqueInterfacePtr<imtbase::IObjectCollectionIterator> iteratorPtr =
						m_invitationCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams);
			const auto collectInvitation = [&](const QByteArray& invitationId, const imtbase::IObjectCollection::DataPtr& dataPtr){
				const auto* invitationPtr = dynamic_cast<const imtauth::ITenantInvitation*>(dataPtr.GetPtr());
				if (invitationPtr == nullptr){
					SendErrorMessage(0, QStringLiteral("The invitation '%1' of a removed user could not be read")
								.arg(QString::fromUtf8(invitationId)), "CUserCollectionControllerComp");
					return;
				}

				const QSet<QByteArray> involvedIds{
							invitationPtr->GetUserId(), invitationPtr->GetInvitedByUserId(), invitationPtr->GetRevokedByUserId()};
				for (const QByteArray& userId : involvedIds){
					if (batchIds.contains(userId)){
						invitationIdsByUser[userId].append(invitationId);
					}
				}
			};

			if (!iteratorPtr.IsValid()){
				bool isRead = false;
				const auto candidates = imtauth::CollectionSelection::SelectIds(
							*m_invitationCollectionCompPtr, expression, QByteArrayList(), &isRead);
				if (!isRead){
					for (const QByteArray& userId : batchIds){
						reportLeftover(userId, QStringLiteral("invitations"));
					}
					continue;
				}
				for (const QByteArray& invitationId : candidates){
					imtbase::IObjectCollection::DataPtr dataPtr;
					if (!m_invitationCollectionCompPtr->GetObjectData(invitationId, dataPtr)){
						dataPtr = imtbase::IObjectCollection::DataPtr();
					}
					collectInvitation(invitationId, dataPtr);
				}
				continue;
			}

			if (iteratorPtr->GetElementsCount() < 0){
				for (const QByteArray& userId : batchIds){
					reportLeftover(userId, QStringLiteral("invitations"));
				}
				continue;
			}
			while (iteratorPtr->Next()){
				imtbase::IObjectCollection::DataPtr dataPtr;
				if (!iteratorPtr->GetObjectData(dataPtr)){
					dataPtr = imtbase::IObjectCollection::DataPtr();
				}
				collectInvitation(iteratorPtr->GetObjectId(), dataPtr);
			}
		}
	}

	QSet<QByteArray> removedInvitationIds;


	for (const QByteArray& userId : elementIds){
		// 1. Clean TenantMemberships directly (bypasses owner protection; owner deletes are blocked in OnBefore)
		QByteArrayList memIds;
		if (m_membershipManagerCompPtr.IsValid()){
			memIds = m_membershipManagerCompPtr->GetMembershipsByUser(userId);
		}
		if (m_membershipCollectionCompPtr.IsValid() && !memIds.isEmpty() && !m_membershipCollectionCompPtr->RemoveElements(memIds)){
			reportLeftover(userId, QStringLiteral("memberships"));
		}

		// 2. Force-clean any remaining TenantEntityBindings for this user (e.g. non-mem cases)
		if (m_bindingManagerCompPtr.IsValid()){
			m_bindingManagerCompPtr->RemoveAllBindingsForEntity(QByteArrayLiteral("Users"), userId);
		}

		// 3. Clean TenantInvitations where user is involved (as target, inviter or revoker)
		QByteArrayList toRemove;
		for (const QByteArray& invitationId : invitationIdsByUser.value(userId)){
			if (!removedInvitationIds.contains(invitationId)){
				toRemove.append(invitationId);
			}
		}
		if (!toRemove.isEmpty()){
			if (!m_invitationCollectionCompPtr->RemoveElements(toRemove)){
				reportLeftover(userId, QStringLiteral("invitations"));
			}
			else{
				removedInvitationIds.unite(QSet<QByteArray>(toRemove.cbegin(), toRemove.cend()));
			}
		}


		// 4. Clean PersonalAccessTokens for the user
		if (m_personalAccessTokenManagerCompPtr.IsValid()){
			QByteArrayList tids = m_personalAccessTokenManagerCompPtr->GetTokenIds(userId);
			for (const QByteArray& tid : tids){
				if (!m_personalAccessTokenManagerCompPtr->DeleteToken(tid)){
					reportLeftover(userId, QStringLiteral("access token '%1'").arg(QString::fromUtf8(tid)));
				}
			}
		}

		// 5. Clean UserSessions for the user
		if (m_sessionCollectionCompPtr.IsValid() && !imtauth::UserSessions::RemoveUserSessions(*m_sessionCollectionCompPtr, userId)){
			reportLeftover(userId, QStringLiteral("sessions"));
		}
	}

	BaseClass::OnAfterRemoveElements(elementIds, gqlRequest);
}


namespace
{


// The restriction joins the filter of the request, which keeps its other settings (e.g. the sorting)
void AddFilterExpression(iprm::CParamsSet& filterParams, const imtbase::IComplexCollectionFilter::FilterExpression& filterExpr)
{
	imtbase::IComplexCollectionFilter* requestFilterPtr = dynamic_cast<imtbase::IComplexCollectionFilter*>(filterParams.GetEditableParameter("ComplexFilter"));
	if (requestFilterPtr != nullptr){
		const imtbase::IComplexCollectionFilter::FilterExpression requestExpr = requestFilterPtr->GetFilterExpression();
		if (requestExpr.fieldFilters.isEmpty() && requestExpr.filterExpressions.isEmpty()){
			requestFilterPtr->SetFilterExpression(filterExpr);
		}
		else{
			imtbase::IComplexCollectionFilter::FilterExpression combinedExpr;
			combinedExpr.logicalOperation = imtbase::IComplexCollectionFilter::LO_AND;
			combinedExpr.filterExpressions << requestExpr << filterExpr;
			requestFilterPtr->SetFilterExpression(combinedExpr);
		}

		return;
	}

	imtbase::CComplexCollectionFilter* complexFilterPtr = new imtbase::CComplexCollectionFilter();
	complexFilterPtr->SetFilterExpression(filterExpr);
	filterParams.SetEditableParameter("ComplexFilter", complexFilterPtr, true);
}


} // anonymous namespace


void CUserCollectionControllerComp::SetAdditionalFilters(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::CGqlParamObject& /*viewParamsGql*/,
			iprm::CParamsSet* filterParamsPtr) const
{
	if (filterParamsPtr == nullptr){
		return;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return;
	}

	// Only the superuser sees the superuser (its row is refused when the list is built): the database leaves it out
	// for the others, so the count and the portions match the rows. The login is the key "Id" of the document
	const imtauth::IUserInfo* contextUserInfoPtr = gqlContextPtr->GetUserInfo();
	if (contextUserInfoPtr == nullptr || !contextUserInfoPtr->IsAdmin()){
		imtbase::CComplexCollectionFilter::FilterExpression superuserExpr;
		superuserExpr.logicalOperation = imtbase::IComplexCollectionFilter::LO_AND;
		superuserExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
					"Id", QVariant(QString::fromUtf8(imtauth::s_superuserLogin)), imtbase::IComplexCollectionFilter::FO_NOT_EQUAL);
		AddFilterExpression(*filterParamsPtr, superuserExpr);
	}

	// No tenant selected (No Organization): users are visible system-wide, no restriction.
	QByteArray tenantId = gqlContextPtr->GetTenantId();
	if (tenantId.isEmpty()){
		return;
	}

	// The tenant filter of the request lets the database select the members, the creator and the users the organization created
	if (m_tenantFilterEnabledAttrPtr.IsValid() && *m_tenantFilterEnabledAttrPtr){
		return;
	}

	if (!m_membershipManagerCompPtr.IsValid()){
		return;
	}

	// A tenant is selected: restrict the list to its active members and its creator.
	imtbase::CComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.logicalOperation = imtbase::IComplexCollectionFilter::LO_OR;

	QByteArrayList membershipIds = m_membershipManagerCompPtr->GetMembershipsByTenant(tenantId);
	for (const QByteArray& membershipId : membershipIds){
		imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->GetMembership(membershipId);
		if (membershipPtr.IsValid() && membershipPtr->IsActive()){
			filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
						"DocumentId", QVariant(membershipPtr->GetUserId()), imtbase::IComplexCollectionFilter::FO_EQUAL);
		}
	}

	if (m_tenantManagerCompPtr.IsValid()){
		imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
		if (tenantPtr.IsValid() && !tenantPtr->GetCreatorId().isEmpty()){
			filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
						"DocumentId", QVariant(tenantPtr->GetCreatorId()), imtbase::IComplexCollectionFilter::FO_EQUAL);
		}
	}

	if (filterExpr.fieldFilters.isEmpty()){
		// No active members: force an empty result instead of falling through to "no filter".
		filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(
					"DocumentId", QVariant(QString()), imtbase::IComplexCollectionFilter::FO_EQUAL);
	}

	AddFilterExpression(*filterParamsPtr, filterExpr);
}


// private methods

bool CUserCollectionControllerComp::CheckExternalUserGroups(
			const imtgql::IGqlContext* contextPtr,
			const QByteArrayList& groups,
			QString& errorMessage) const
{
	if (groups.isEmpty()){
		return true;
	}

	const imtauth::IUserInfo* callerPtr = contextPtr != nullptr ? contextPtr->GetUserInfo() : nullptr;
	if (callerPtr == nullptr){
		errorMessage = QStringLiteral("The caller of the request is required");

		return false;
	}

	// Read the groups with their roles at the source. A group can grant a product the user itself does not name.
	const TenantUserSources sources{
		m_objectCollectionCompPtr.GetPtr(),
		m_roleCollectionCompPtr.GetPtr(),
		m_userGroupCollectionCompPtr.GetPtr(),
		m_bindingManagerCompPtr.GetPtr(),
		m_delegatedAccessCompPtr.GetPtr()
	};
	imtservergql::CAuthorizationSnapshot snapshot(nullptr, sources.roleCollectionPtr, sources.groupCollectionPtr);
	QHash<QByteArray, QByteArrayList> grants;
	const bool complete = CheckJoinedUserGroupsWith(&snapshot, {}, groups, errorMessage, [&](const imtauth::IUserGroupInfo& group){
		for (const QByteArray& productId : group.GetProducts()){
			const QByteArrayList permissions = group.GetPermissions(productId);
			if (!permissions.isEmpty()){
				grants[productId] += permissions;
			}
		}

		return true;
	});
	if (!complete || !snapshot.IsComplete(errorMessage)){
		return false;
	}

	if (!CheckGrantedPermissions(contextPtr, {}, grants.take(contextPtr->GetProductId()), errorMessage, false)){
		return false;
	}
	if (grants.isEmpty() || (callerPtr->IsAdmin() && !contextPtr->HasPermissionBoundary())){
		return true;
	}

	// A personal token or a server token limits this request to its own product.
	if (contextPtr->HasPermissionBoundary()){
		errorMessage = QStringLiteral("The token does not allow grants in another product");

		return false;
	}

	const QByteArray tenantId = contextPtr->GetTenantId();
	const QByteArray userId = contextPtr->GetUserId();
	QByteArrayList scope;
	bool isOwner = false;
	bool delegatedOnly = false;
	if (!tenantId.isEmpty()){
		bool isRead = false;
		const imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr.IsValid()
					? m_tenantManagerCompPtr->GetTenant(tenantId, &isRead) : imtauth::ITenantInfoUniquePtr();
		if (!isRead || !tenantPtr.IsValid() || !tenantPtr->IsActive() || userId.isEmpty() || sources.bindingManagerPtr == nullptr){
			errorMessage = QStringLiteral("The organization of the caller could not be verified");

			return false;
		}

		isOwner = contextPtr->IsTenantOwner() && tenantPtr->GetOwnerId() == userId;
		scope = imtauth::RestrictPermissions(tenantPtr->GetTenantPermissions(), contextPtr->GetTenantPermissions());
		delegatedOnly = !imtauth::IsOrganizationMember(
					tenantId, tenantPtr->GetOwnerId(), tenantPtr->GetCreatorId(), userId, m_membershipManagerCompPtr.GetPtr(), nullptr, &isRead);
		if (!isRead){
			errorMessage = QStringLiteral("The membership of the caller could not be read");

			return false;
		}
	}

	// ComputeTenantUser detaches its providers after resolving one product. The other entries in the request user
	// can still hold personal permissions and cannot resolve the organization's roles. Compute each product once.
	for (auto it = grants.cbegin(); it != grants.cend(); ++it){
		const QByteArray& productId = it.key();
		QByteArrayList heldPermissions;
		if (tenantId.isEmpty()){
			heldPermissions = callerPtr->GetPermissions(productId);
		}
		else if (isOwner){
			heldPermissions = scope;
		}
		else{
			istd::IChangeableUniquePtr userPtr;
			if (ComputeTenantUser(sources, userId, tenantId, productId, userPtr, errorMessage, delegatedOnly) != imtservergql::CAuthorizationSnapshot::RS_READ){
				if (errorMessage.isEmpty()){
					errorMessage = QStringLiteral("The permissions of the caller could not be read");
				}

				return false;
			}
			const imtauth::IUserInfo& user = dynamic_cast<const imtauth::IUserInfo&>(*userPtr);
			if (user.IsEnabled()){
				heldPermissions = imtauth::RestrictPermissions(user.GetPermissions(productId), scope);
			}
		}

		if (!CheckGroupPermissions(productId, heldPermissions, it.value(), errorMessage)){
			return false;
		}
	}

	return true;
}


bool CUserCollectionControllerComp::CheckUserGrants(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& objectId,
			const imtauth::IUserInfo* previousPtr,
			const imtauth::IUserInfo& user,
			QString& errorMessage) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray productId = gqlContextPtr != nullptr ? gqlContextPtr->GetProductId() : QByteArray();

	if (previousPtr != nullptr && !CheckUserAccountChange(gqlContextPtr, m_bindingManagerCompPtr.GetPtr(), objectId, *previousPtr, user, errorMessage)){
		return false;
	}

	if (!CheckJoinedUserGroups(gqlContextPtr, m_userGroupInfoProviderCompPtr.GetPtr(), previousPtr != nullptr ? previousPtr->GetGroups() : QByteArrayList(), user.GetGroups(), errorMessage)){
		return false;
	}

	if (!CheckOtherProductsUnchanged(gqlContextPtr, previousPtr, user, errorMessage)
				|| !CheckAddedRolesOfProducts(m_roleInfoProviderCompPtr.GetPtr(), previousPtr, user, errorMessage)){
		return false;
	}

	imtauth::ITenantEntityBindingManager* bindingManagerPtr = m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr;
	if (!CheckAssignmentsOfOrganization(
				gqlContextPtr,
				bindingManagerPtr,
				previousPtr,
				user,
				errorMessage)){
		return false;
	}

	return CheckGrantedPermissions(gqlContextPtr, previousPtr != nullptr ? previousPtr->GetPermissions(productId) : QByteArrayList(), user.GetPermissions(productId), errorMessage);
}


} // namespace imtauth
