// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CUserGroupCollectionControllerComp.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Groups.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>


// STL includes
#include <vector>

// Qt includes
#include <QtCore/QMutexLocker>
#include <QtCore/QUuid>

// ACF includes
#include <iqt/iqt.h>
#include <istd/TInterfacePtr.h>
#include <istd/CChangeGroup.h>

// ImtCore includes
#include <imtauth/CUserGroupDocumentValidatorComp.h>
#include <imtcol/imtcol.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/IUserInfoProvider.h>
#include <imtauth/imtauth.h>
#include <imtauthgql/CAssignmentCollector.h>
#include <imtauthgql/imtauthgql.h>
#include <imtbase/imtbase.h>
#include <imtbase/IIdentifiable.h>
#include <imtbase/IObjectCollectionIterator.h>


namespace imtauthgql
{


/**
	A group stored under a new identity is no mirror of an external system group:
	the synchronization of that system would remove it as a vanished mirror.
	The SID identifies the directory group of a mirror, it is not taken over.
*/
static void ResetToInternalSystem(imtauth::IUserGroupInfo& groupInfo)
{
	for (const imtauth::IUserGroupInfo::SystemInfo& systemInfo : groupInfo.GetSystemInfos()){
		groupInfo.RemoveFromSystem(systemInfo.systemId);
	}

	groupInfo.AddToSystem(imtauth::IUserGroupInfo::SystemInfo());
	groupInfo.SetSid(QByteArray());
}


// protected methods

bool CUserGroupCollectionControllerComp::FillObjectFromRepresentation(
			const sdl::V1_0::imtauth::CGroupData& groupDataRepresentation,
			istd::IChangeable& object,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	auto userGroupInfoPtr = dynamic_cast<imtauth::CIdentifiableUserGroupInfo*>(&object);
	if (userGroupInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast user group instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CUserGroupCollectionControllerComp");
		return false;
	}

	userGroupInfoPtr->SetId(newObjectId);

	QByteArray productId;
	if (groupDataRepresentation.productId){
		productId = *groupDataRepresentation.productId;
	}

	QString name;
	if (groupDataRepresentation.name){
		name = *groupDataRepresentation.name;
	}
	if (name.isEmpty()){
		errorMessage = QStringLiteral("Group name cannot be empty");
		return false;
	}

	userGroupInfoPtr->SetName(name);

	if (groupDataRepresentation.description){
		userGroupInfoPtr->SetDescription(*groupDataRepresentation.description);
	}

	userGroupInfoPtr->SetUsers(CAssignmentCollector::GetDirectIds(groupDataRepresentation.users));

	// The system of a group is not editable: groups created here are internal, LDAP groups are created by the synchronization.
	if (userGroupInfoPtr->GetSystemInfos().isEmpty()){
		userGroupInfoPtr->AddToSystem(imtauth::IUserGroupInfo::SystemInfo());
	}

	// The group editor shows all roles of the group: all are set, the direct permissions stay
	SetRolesInTenant(*userGroupInfoPtr, productId, CAssignmentCollector::GetDirectIds(groupDataRepresentation.roles), QByteArray(), nullptr);

	for (const QByteArray& parentGroupId : CAssignmentCollector::GetDirectIds(groupDataRepresentation.parentGroups)){
		if (imtauth::CreatesGroupCycle(userGroupInfoPtr->GetUserGroupProvider(), newObjectId, parentGroupId)){
			QString parentGroupName = QString::fromUtf8(parentGroupId);
			if (userGroupInfoPtr->GetUserGroupProvider() != nullptr){
				imtauth::IUserGroupInfoSharedPtr parentGroupPtr = userGroupInfoPtr->GetUserGroupProvider()->GetUserGroup(parentGroupId);
				if (parentGroupPtr.IsValid()){
					parentGroupName = parentGroupPtr->GetName();
				}
			}
			errorMessage = QStringLiteral("Group '%1' cannot be a parent group: it would create a cycle").arg(parentGroupName);
			return false;
		}
		userGroupInfoPtr->AddParentGroup(parentGroupId);
	}

	return true;
}


// reimplemented (sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase)

sdl::V1_0::imtbase::CDuplicateElementsPayload CUserGroupCollectionControllerComp::OnDuplicateElements(
			const sdl::V1_0::imtbase::CDuplicateElementsGqlRequest& duplicateElementsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CDuplicateElementsPayload response;

	if (!m_objectCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'ObjectCollection' was not set", "CUserGroupCollectionControllerComp");
		return response;
	}

	sdl::V1_0::imtbase::DuplicateElementsRequestArguments arguments = duplicateElementsRequest.GetRequestedArguments();
	QByteArrayList elementIds;
	if (arguments.input->elementIds.HasValue()){
		elementIds = arguments.input->elementIds->ToList();
	}

	QString name;
	if (arguments.input->name.HasValue()){
		name = *arguments.input->name;
	}

	if (elementIds.isEmpty()){
		errorMessage = QStringLiteral("Unable to duplicate elements. Error: Element-IDs is empty");
		return response;
	}

	if (!CheckObjectAccess(gqlRequest, elementIds, imtauth::IDocumentShareInfo::DAL_VIEW, errorMessage)){
		return response;
	}

	response.success = false;

	struct Duplicate
	{
		QByteArray id;
		QByteArray typeId;
		QString name;
		istd::IChangeableUniquePtr objectPtr;
	};
	std::vector<Duplicate> duplicates;

	// Validate every renamed copy as a new object before inserting any of them.
	for (const QByteArray& elementId : elementIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!m_objectCollectionCompPtr->GetObjectData(elementId, dataPtr) || !dataPtr.IsValid()){
			errorMessage = QStringLiteral("Unable to read group to duplicate");
			return response;
		}

		Duplicate duplicate;
		duplicate.objectPtr = dataPtr->CloneMe();
		if (!duplicate.objectPtr.IsValid()){
			errorMessage = QStringLiteral("Unable to clone group to duplicate");
			return response;
		}

		duplicate.id = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
		duplicate.typeId = m_objectCollectionCompPtr->GetObjectTypeId(elementId);
		duplicate.name = elementIds.size() == 1 ? name :
					m_objectCollectionCompPtr->GetElementInfo(elementId, imtbase::ICollectionInfo::EIT_NAME).toString() + QStringLiteral(" Copy");
		imtbase::SetObjectUuid(duplicate.objectPtr.GetPtr(), duplicate.id);

		auto clonedGroupInfoPtr = dynamic_cast<imtauth::IUserGroupInfo*>(duplicate.objectPtr.GetPtr());
		if (clonedGroupInfoPtr != nullptr){
			clonedGroupInfoPtr->SetId(duplicate.id);
			clonedGroupInfoPtr->SetName(duplicate.name);
			ResetToInternalSystem(*clonedGroupInfoPtr);
		}

		if (!CheckObjectData(gqlRequest, QByteArray(), *duplicate.objectPtr.GetPtr(), errorMessage)){
			return response;
		}
		duplicates.push_back(std::move(duplicate));
	}

	istd::CChangeGroup changeGroup(m_objectCollectionCompPtr.GetPtr());
	for (const Duplicate& duplicate : duplicates){
		if (m_objectCollectionCompPtr->InsertNewObject(duplicate.typeId, duplicate.name, QString(), duplicate.objectPtr.GetPtr(), duplicate.id).isEmpty()){
			errorMessage = QStringLiteral("Unable to insert duplicated group");
			return response;
		}
	}

	response.success = true;

	return response;
}


sdl::V1_0::imtbase::CVisualStatus CUserGroupCollectionControllerComp::OnGetObjectVisualStatus(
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
				QT_TR_NOOP("Groups"),
				"imtauthgql::CUserGroupCollectionControllerComp",
				*response.text);

	return response;
}


sdl::V1_0::imtbase::CGetElementMetaInfoPayload CUserGroupCollectionControllerComp::OnGetElementMetaInfo(
			const sdl::V1_0::imtbase::CGetElementMetaInfoGqlRequest& getElementMetaInfoRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtbase::CGetElementMetaInfoPayload response;
	sdl::V1_0::imtbase::GetElementMetaInfoRequestArguments arguments = getElementMetaInfoRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->elementId){
		objectId = *arguments.input->elementId;
	}

	QByteArray productId = gqlRequest.GetHeader("productId");

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		auto userGroupInfoPtr = dynamic_cast<const imtauth::IUserGroupInfo*>(dataPtr.GetPtr());
		if (userGroupInfoPtr != nullptr){
			sdl::V1_0::imtbase::CElementMetaInfo elementMetaInfo;
		
			imtsdl::TElementList<sdl::V1_0::imtbase::CParameter> infoParams;

			QStringList sourceNames;
			for (const imtauth::IUserGroupInfo::SystemInfo& systemInfo : userGroupInfoPtr->GetSystemInfos()){
				sourceNames << (systemInfo.systemName.isEmpty() ? QStringLiteral("Internal") : systemInfo.systemName);
			}

			sdl::V1_0::imtbase::CParameter sourceParameter;
			sourceParameter.id = QByteArrayLiteral("Source");
			sourceParameter.typeId = QByteArrayLiteral("Text");
			sourceParameter.name = QStringLiteral("Source");
			sourceParameter.data = sourceNames.isEmpty() ? QStringLiteral("Internal") : sourceNames.join(QStringLiteral(", "));
			infoParams << sourceParameter;

			sdl::V1_0::imtbase::CParameter parentGroupsParameter;
			parentGroupsParameter.id = QByteArrayLiteral("ParentGroups");
			parentGroupsParameter.typeId = QByteArrayLiteral("TextList");
			parentGroupsParameter.name = QStringLiteral("Parent Groups");

			if (m_userGroupInfoProviderCompPtr.IsValid()){
				imtauth::IUserGroupInfo::GroupIds groupIds = userGroupInfoPtr->GetParentGroups();
				if (groupIds.isEmpty()){
					parentGroupsParameter.data = QStringLiteral("No parent groups");
				}
				else{
					QString parentGroupsData;
					for (const QByteArray& groupId : groupIds){
						imtauth::IUserGroupInfoSharedPtr parentGroupInfoPtr = m_userGroupInfoProviderCompPtr->GetUserGroup(groupId);
						if (parentGroupInfoPtr.IsValid()){
							QString groupName = parentGroupInfoPtr->GetName();
							parentGroupsData += groupName + "\n";
						}
					}
					parentGroupsParameter.data = parentGroupsData;
				}
			}

			infoParams << parentGroupsParameter;

			sdl::V1_0::imtbase::CParameter usersParameter;
			usersParameter.id = QByteArrayLiteral("Users");
			usersParameter.typeId = QByteArrayLiteral("TextList");
			usersParameter.name = QStringLiteral("Users");

			if (m_userInfoProviderCompPtr.IsValid()){
				imtauth::IUserGroupInfo::UserIds userIds = imtauth::CUserGroupInfo::GetOwnUsers(*userGroupInfoPtr);
				if (userIds.isEmpty()){
					usersParameter.data = QStringLiteral("No users");
				}
				else{
					QString usersData;
					for (const QByteArray& groupUserId : userIds){
						imtauth::IUserInfoUniquePtr userInfoPtr = m_userInfoProviderCompPtr->GetUser(groupUserId);
						if (userInfoPtr.IsValid()){
							QString userName = userInfoPtr->GetName();
							usersData += userName + "\n";
						}
					}
					usersParameter.data = usersData;
				}
			}

			infoParams << usersParameter;

			sdl::V1_0::imtbase::CParameter rolesParameter;
			rolesParameter.id = QByteArrayLiteral("Roles");
			rolesParameter.typeId = QByteArrayLiteral("TextList");
			rolesParameter.name = QStringLiteral("Roles");

			if (m_roleInfoProviderCompPtr.IsValid()){
				imtauth::IUserGroupInfo::RoleIds roleIds = userGroupInfoPtr->GetRoles(productId);
				if (roleIds.isEmpty()){
					rolesParameter.data = QStringLiteral("No roles");
				}
				else{
					QString rolesData;
					for (const QByteArray& roleId : roleIds){
						imtauth::IRoleUniquePtr roleInfoPtr = m_roleInfoProviderCompPtr->GetRole(roleId);
						if (roleInfoPtr.IsValid()){
							QString roleName = roleInfoPtr->GetRoleName();

							rolesData += roleName + "\n";
						}
					}
					rolesParameter.data = rolesData;
				}
			}

			infoParams << rolesParameter;
			elementMetaInfo.infoParams = infoParams;

			response.elementMetaInfo = elementMetaInfo;
		}
	}

	return response;
}

// reimplemented (sdl::V1_0::imtauth::CGroupCollectionControllerCompBase)

bool CUserGroupCollectionControllerComp::CreateRepresentationFromObject(
			const imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtauth::CGroupsListGqlRequest& groupsListRequest,
			sdl::V1_0::imtauth::CGroupItemData& representationObject,
			QString& errorMessage) const
{
	QByteArray objectId = objectCollectionIterator.GetObjectId();
	QByteArray productId;
	if (groupsListRequest.GetRequestedArguments().input->productId){
		productId = *groupsListRequest.GetRequestedArguments().input->productId;
	}

	const imtauth::IUserGroupInfo* userGroupInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr userDataPtr;
	if (objectCollectionIterator.GetObjectData(userDataPtr)){
		userGroupInfoPtr = dynamic_cast<const imtauth::IUserGroupInfo*>(userDataPtr.GetPtr());
	}

	if (userGroupInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object '%1'").arg(objectId);
		SendErrorMessage(0, errorMessage, "CUserGroupCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtauth::GroupsListRequestInfo requestInfo = groupsListRequest.GetRequestInfo();

	if (requestInfo.items.isIdRequested){
		representationObject.id = QByteArray(objectId);
	}

	if (requestInfo.items.isTypeIdRequested){
		representationObject.typeId = objectCollectionIterator.GetObjectTypeId();
	}

	if (requestInfo.items.isNameRequested){
		representationObject.name = QString(userGroupInfoPtr->GetName());
	}

	if (requestInfo.items.isRolesRequested){
		representationObject.roles = QByteArray(userGroupInfoPtr->GetRoles(productId).join(';'));
	}

	if (requestInfo.items.isUsersCountRequested){
		representationObject.usersCount = int(imtauth::CUserGroupInfo::GetOwnUsers(*userGroupInfoPtr).count());
	}

	if (requestInfo.items.isParentGroupsRequested){
		representationObject.parentGroups = QByteArray(userGroupInfoPtr->GetParentGroups().join(';'));
	}

	if (requestInfo.items.isDescriptionRequested){
		representationObject.description = QString(userGroupInfoPtr->GetDescription());
	}

	if (requestInfo.items.isSystemIdRequested){
		QByteArrayList systemIdList;
		for (const imtauth::IUserGroupInfo::SystemInfo& systemInfo : userGroupInfoPtr->GetSystemInfos()){
			systemIdList << systemInfo.systemId;
		}

		representationObject.systemId = QByteArray(systemIdList.join(';'));
	}

	if (requestInfo.items.isSystemNameRequested){
		QStringList systemNameList;
		for (const imtauth::IUserGroupInfo::SystemInfo& systemInfo : userGroupInfoPtr->GetSystemInfos()){
			if (systemInfo.systemName.isEmpty()){
				systemNameList << QT_TR_NOOP("Internal");
			}
			else{
				systemNameList << systemInfo.systemName;
			}
		}

		representationObject.systemName = QString(systemNameList.join(';'));
	}

	if (requestInfo.items.isAddedRequested){
		representationObject.added = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "Added"));
	}

	if (requestInfo.items.isLastModifiedRequested){
		representationObject.lastModified = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "LastModified"));
	}

	return true;
}


istd::IChangeableUniquePtr CUserGroupCollectionControllerComp::CreateObjectFromRepresentation(
			const sdl::V1_0::imtauth::CGroupData& groupDataRepresentation,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	if (!m_userGroupInfoFactCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create object from representation. Error: Attribute 'm_userGroupInfoFactCompPtr' was not set");
		SendErrorMessage(0, errorMessage, "CUserGroupCollectionControllerComp");

		return nullptr;
	}

	imtauth::IUserGroupInfoUniquePtr userGroupInstancePtr = m_userGroupInfoFactCompPtr.CreateInstance();
	if (!userGroupInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create group instance. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CUserGroupCollectionControllerComp");

		return nullptr;
	}

	auto userGroupInfoPtr = dynamic_cast<imtauth::CIdentifiableUserGroupInfo*>(userGroupInstancePtr.GetPtr());
	if (userGroupInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast user group instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CUserGroupCollectionControllerComp");

		return nullptr;
	}

	if (groupDataRepresentation.id){
		newObjectId = *groupDataRepresentation.id;
	}
	if (newObjectId.isEmpty()){
		newObjectId = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}
	userGroupInfoPtr->SetObjectUuid(newObjectId);

	if (!FillObjectFromRepresentation(groupDataRepresentation, *userGroupInfoPtr, newObjectId, errorMessage)){
		return nullptr;
	}

	return userGroupInstancePtr;
}


bool CUserGroupCollectionControllerComp::CreateRepresentationFromObject(
			const istd::IChangeable& data,
			const sdl::V1_0::imtauth::CGroupItemGqlRequest& groupItemRequest,
			sdl::V1_0::imtauth::CGroupData& representationPayload,
			QString& errorMessage) const
{
	auto userGroupInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserGroupInfo*>(&data);
	if (userGroupInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CUserGroupCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtauth::GroupItemRequestArguments arguments = groupItemRequest.GetRequestedArguments();

	QByteArray productId;
	if (arguments.input->productId){
		productId = *arguments.input->productId;
	}

	// An empty product collects the roles of all products: only a superuser sees them, anybody else the product of the request
	const imtgql::IGqlContext* gqlContextPtr = groupItemRequest.GetRequestContext();
	const imtauth::IUserInfo* contextUserPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if (productId.isEmpty() && (contextUserPtr == nullptr || !contextUserPtr->IsAdmin())){
		productId = gqlContextPtr != nullptr ? gqlContextPtr->GetProductId() : QByteArray();
		if (productId.isEmpty()){
			errorMessage = QStringLiteral("The product of the request is not known");

			return false;
		}
	}

	representationPayload.id = QByteArray(userGroupInfoPtr->GetObjectUuid());
	representationPayload.name = QString(userGroupInfoPtr->GetName());
	representationPayload.description = QString(userGroupInfoPtr->GetDescription());
	representationPayload.productId = productId;

	CAssignmentCollector collector;
	collector.CollectGroup(*userGroupInfoPtr, userGroupInfoPtr->GetObjectUuid(), productId);
	collector.FillGroup(representationPayload);

	imtsdl::TElementList<sdl::V1_0::imtauth::CGroupSystemInfo> systemInfoList;
	for (const imtauth::IUserGroupInfo::SystemInfo& systemInfo : userGroupInfoPtr->GetSystemInfos()){
		sdl::V1_0::imtauth::CGroupSystemInfo info;

		info.id = QByteArray(systemInfo.systemId);

		if (systemInfo.systemId.isEmpty()){
			info.name = QStringLiteral("Internal");
		}
		else{
			info.name = QString(systemInfo.systemName);
		}

		info.enabled = bool(systemInfo.enabled);

		systemInfoList << info;
	}
	representationPayload.systemInfos = std::move(systemInfoList);

	return true;
}


bool CUserGroupCollectionControllerComp::UpdateObjectFromRepresentationRequest(
			const imtgql::CGqlRequest& rawGqlRequest,
			const sdl::V1_0::imtauth::CGroupUpdateGqlRequest& groupUpdateRequest,
			istd::IChangeable& object,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CGroupData representation;
	
	istd::TNullableValue<sdl::V1_0::imtauth::CGroupDataInput> input = groupUpdateRequest.GetRequestedArguments().input;
	if (input && input->item){
		representation = *input->item;
	}

	imtauth::CIdentifiableUserGroupInfo* userGroupInfoPtr = dynamic_cast<imtauth::CIdentifiableUserGroupInfo*>(&object);
	if (userGroupInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast user group instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CUserGroupCollectionControllerComp");

		return false;
	}

	QByteArray objectId = userGroupInfoPtr->GetObjectUuid();

	const istd::IChangeableUniquePtr previousPtr = userGroupInfoPtr->CloneMe();

	QByteArrayList groupIds = userGroupInfoPtr->GetParentGroups();
	for (const QByteArray& groupId : groupIds){
		userGroupInfoPtr->RemoveParentGroup(groupId);
	}

	QByteArrayList userIds = userGroupInfoPtr->GetUsers();
	for (const QByteArray& userId : userIds){
		userGroupInfoPtr->RemoveUser(userId);
	}

	if (!FillObjectFromRepresentation(representation, object, objectId, errorMessage)){
		return false;
	}

	if (!CheckGroupGrants(rawGqlRequest, dynamic_cast<const imtauth::IUserGroupInfo*>(previousPtr.GetPtr()), *userGroupInfoPtr, errorMessage)){
		return false;
	}

	return ValidateGroupForTenant(rawGqlRequest, *userGroupInfoPtr, objectId, errorMessage);
}


istd::IChangeableUniquePtr CUserGroupCollectionControllerComp::CreateObjectFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	istd::IChangeableUniquePtr objectPtr = BaseClass::CreateObjectFromRequest(gqlRequest, newObjectId, errorMessage);
	if (!objectPtr.IsValid()){
		return nullptr;
	}

	const imtauth::IUserGroupInfo* userGroupInfoPtr = dynamic_cast<const imtauth::IUserGroupInfo*>(objectPtr.GetPtr());
	if (userGroupInfoPtr == nullptr || !ValidateGroupForTenant(gqlRequest, *userGroupInfoPtr, newObjectId, errorMessage)){
		return nullptr;
	}

	if (!CheckGroupGrants(gqlRequest, nullptr, *userGroupInfoPtr, errorMessage)){
		return nullptr;
	}

	return objectPtr;
}


bool CUserGroupCollectionControllerComp::CheckObjectData(const imtgql::CGqlRequest& gqlRequest, const QByteArray& objectId, const istd::IChangeable& object, QString& errorMessage) const
{
	const imtauth::IUserGroupInfo* groupPtr = dynamic_cast<const imtauth::IUserGroupInfo*>(&object);
	if (groupPtr == nullptr){
		errorMessage = QStringLiteral("Invalid group data");

		return false;
	}

	imtbase::IObjectCollection::DataPtr storedDataPtr;
	const imtauth::IUserGroupInfo* storedGroupPtr = nullptr;
	if (!objectId.isEmpty() && m_objectCollectionCompPtr->GetObjectData(objectId, storedDataPtr)){
		storedGroupPtr = dynamic_cast<const imtauth::IUserGroupInfo*>(storedDataPtr.GetPtr());
	}

	return CheckGroupGrants(gqlRequest, storedGroupPtr, *groupPtr, errorMessage)
				&& ValidateGroupForTenant(gqlRequest, *groupPtr, objectId, errorMessage);
}


bool CUserGroupCollectionControllerComp::ConvertObject(const istd::IChangeable& source, istd::IChangeable& target, QString& errorMessage) const
{
	if (!BaseClass::ConvertObject(source, target, errorMessage)){
		return false;
	}

	// An imported group without its own identity is stored under a new ID and therefore belongs to the internal system.
	// A group keeping its stored ID (e.g. a re-imported LDAP mirror) keeps its system.
	if (imtbase::GetObjectUuid(&source).isEmpty()){
		auto targetGroupInfoPtr = dynamic_cast<imtauth::IUserGroupInfo*>(&target);
		if (targetGroupInfoPtr != nullptr){
			ResetToInternalSystem(*targetGroupInfoPtr);
		}
	}

	return true;
}


imtauth::CTenantFilterParam* CUserGroupCollectionControllerComp::CreateTenantFilterParam(const imtgql::CGqlRequest& gqlRequest) const
{
	/**
		The server of a product works in no organization, but it mails and notifies the members of the groups its documents name.
		It reads such a group by its ID; the lists and the changes stay within the organizations.
	*/
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (		gqlContextPtr != nullptr &&
				gqlRequest.GetCommandId() == sdl::V1_0::imtbase::CGetObjectDataGqlRequest::GetCommandId() &&
				!imtgql::GetSenderServerProductId(*gqlContextPtr).isEmpty() &&
				imtauth::HasPermission(imtservergql::GetUserPermissions(*gqlContextPtr), QByteArrayLiteral("/Administration/Groups/View"))){
		return nullptr;
	}

	return BaseClass::CreateTenantFilterParam(gqlRequest);
}


// reimplemented (imtservergql::CGqlRequestHandlerCompBase)

QJsonObject CUserGroupCollectionControllerComp::CreateInternalResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (gqlRequest.GetRequestType() != imtgql::IGqlRequest::RT_MUTATION){
		return BaseClass::CreateInternalResponse(gqlRequest, errorMessage);
	}

	// A group change must not interleave with the read-modify-write of the LDAP group synchronization.
	QMutexLocker locker(&imtauth::CUserGroupInfo::GetUpdateMutex());

	return BaseClass::CreateInternalResponse(gqlRequest, errorMessage);
}


// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)

bool CUserGroupCollectionControllerComp::CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!CheckAdministeredProducts(gqlRequest, errorMessage)){
		return false;
	}

	QByteArrayList availableGroupIds;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
		if (userInfoPtr != nullptr){
			availableGroupIds = userInfoPtr->GetGroups();
		}
	}

	QByteArray commandId = gqlRequest.GetCommandId();
	if (commandId == sdl::V1_0::imtauth::CGroupItemGqlRequest::GetCommandId() ||
		commandId == sdl::V1_0::imtbase::CGetObjectDataGqlRequest::GetCommandId() ||
		commandId == sdl::V1_0::imtbase::CGetObjectTypeIdGqlRequest::GetCommandId()){
		return true;
	}

	// Users given permissions by the contracts of the organization
	if (gqlContextPtr != nullptr && m_delegatedAccessCompPtr.IsValid()){
		const QByteArray userId = gqlContextPtr->GetUserId();
		const QByteArray currentTenantId = gqlContextPtr->GetTenantId();
		if (!userId.isEmpty() && !currentTenantId.isEmpty() && m_delegatedAccessCompPtr->HasDelegatedAccess(userId, currentTenantId, gqlContextPtr->GetProductId())){
			return true;
		}
	}

	return BaseClass::CheckPermissions(gqlRequest, errorMessage);
}


// private methods

bool CUserGroupCollectionControllerComp::CheckGroupGrants(
			const imtgql::CGqlRequest& gqlRequest,
			const imtauth::IUserGroupInfo* previousPtr,
			const imtauth::IUserGroupInfo& group,
			QString& errorMessage) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IRoleInfoProvider* roleProviderPtr = m_roleInfoProviderCompPtr.IsValid() ? m_roleInfoProviderCompPtr.GetPtr() : group.GetRoleProvider();
	if (!CheckOtherProductsUnchanged(gqlContextPtr, previousPtr, group, errorMessage)
				|| !CheckAddedRolesOfProducts(roleProviderPtr, previousPtr, group, errorMessage)){
		return false;
	}

	const QByteArray productId = gqlContextPtr != nullptr ? gqlContextPtr->GetProductId() : QByteArray();
	const bool hasNewUsers = HasNewGroupMembers(
				previousPtr != nullptr ? imtauth::CUserGroupInfo::GetOwnUsers(*previousPtr) : QByteArrayList(),
				imtauth::CUserGroupInfo::GetOwnUsers(group));

	if (hasNewUsers && !CheckGroupGrantsInOtherProducts(gqlContextPtr, group, errorMessage)){
		return false;
	}

	// New members get all permissions of the group, the others only what the change adds
	const QByteArrayList previousPermissions = (previousPtr != nullptr && !hasNewUsers) ? previousPtr->GetPermissions(productId) : QByteArrayList();

	return CheckGrantedPermissions(gqlContextPtr, previousPermissions, group.GetPermissions(productId), errorMessage);
}


bool CUserGroupCollectionControllerComp::ValidateGroupForTenant(
			const imtgql::CGqlRequest& gqlRequest,
			const imtauth::IUserGroupInfo& userGroup,
			const QByteArray& objectId,
			QString& errorMessage) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	const QByteArray tenantId = gqlContextPtr != nullptr ? imtgql::GetDataTenantId(*gqlContextPtr, tenantType) : QByteArray();

	if (!imtauth::CUserGroupDocumentValidatorComp::CheckGroupNameUnique(
				*m_objectCollectionCompPtr,
				objectId,
				userGroup.GetName(),
				tenantId,
				tenantType,
				errorMessage)){
		return false;
	}

	return imtauth::CUserGroupDocumentValidatorComp::CheckParentGroupsInTenant(*m_objectCollectionCompPtr, userGroup.GetParentGroups(), tenantId, tenantType, errorMessage);
}


} // namespace imtauth
