// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CGroupCollectionDocumentServiceComp.h>


// Qt includes
#include <QUuid>

// ImtCore includes
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/IUserGroupInfo.h>
#include <imtauth/imtauth.h>
#include <imtauthgql/CAssignmentCollector.h>
#include <imtauthgql/imtauthgql.h>
#include <imtdoc/imtdoc.h>
#include <imtservergql/imtservergql.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/GroupCollectionDocumentService.h>


namespace imtauthgql
{


// protected methods

// reimplemented (CGroupCollectionDocumentServiceGqlHandlerCompBase)

sdl::V1_0::imtauth::CGroupData CGroupCollectionDocumentServiceComp::OnGetGroupRepresentation(
		const sdl::V1_0::imtauth::CGetGroupRepresentationGqlRequest& getGroupRepresentationRequest,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& errorMessage) const
{
	sdl::V1_0::imtauth::GetGroupRepresentationRequestArguments arguments = getGroupRepresentationRequest.GetRequestedArguments();
	QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	QByteArray objectId;
	if (arguments.input->id){
		objectId = *arguments.input->id;
	}

	if (objectId.isEmpty()){
		errorMessage = QStringLiteral("Missing document ID");
		return sdl::V1_0::imtauth::CGroupData();
	}

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, objectId, documentPtr);
	if (!documentPtr.IsValid()){
		errorMessage = QStringLiteral("Document not found");
		return sdl::V1_0::imtauth::CGroupData();
	}

	const imtauth::CIdentifiableUserGroupInfo* groupPtr = dynamic_cast<const imtauth::CIdentifiableUserGroupInfo*>(documentPtr.GetPtr());
	if (groupPtr == nullptr){
		errorMessage = QStringLiteral("Invalid document type");
		return sdl::V1_0::imtauth::CGroupData();
	}

	sdl::V1_0::imtauth::CGroupData response;
	response.id = groupPtr->GetObjectUuid();
	response.name = groupPtr->GetName();
	response.description = groupPtr->GetDescription();

	// Roles are productId-scoped on IPrincipal; only a superuser sees the roles of all products.
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* contextUserPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	const bool isProductBound = contextUserPtr != nullptr && !contextUserPtr->IsAdmin();
	const QByteArray productId = isProductBound ? gqlContextPtr->GetProductId() : QByteArray();
	// An empty product would collect the roles of all products
	if (isProductBound && productId.isEmpty()){
		errorMessage = QStringLiteral("The product of the request is not known");
		return sdl::V1_0::imtauth::CGroupData();
	}

	CAssignmentCollector collector;
	collector.CollectGroup(*groupPtr, groupPtr->GetObjectUuid(), productId, getGroupRepresentationRequest.GetRequestInfo().isUsersRequested);
	collector.FillGroup(response);

	imtsdl::TElementList<sdl::V1_0::imtauth::CGroupSystemInfo> systemInfoList;
	for (const imtauth::IUserGroupInfo::SystemInfo& systemInfo : groupPtr->GetSystemInfos()){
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
	response.systemInfos = std::move(systemInfoList);

	return response;
}


sdl::V1_0::imtbase::CDocumentOperationStatus CGroupCollectionDocumentServiceComp::OnUpdateGroupFromRepresentation(
		const sdl::V1_0::imtauth::CUpdateGroupFromRepresentationGqlRequest& updateGroupFromRepresentationRequest,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& errorMessage) const
{
	sdl::V1_0::imtauth::UpdateGroupFromRepresentationRequestArguments arguments = updateGroupFromRepresentationRequest.GetRequestedArguments();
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

	QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, documentId, documentPtr);
	if (!documentPtr.IsValid()){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	imtauth::CIdentifiableUserGroupInfo* groupPtr = dynamic_cast<imtauth::CIdentifiableUserGroupInfo*>(documentPtr.GetPtr());
	if (groupPtr == nullptr){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	const QByteArray contextProductId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetProductId() : QByteArray();
	const QByteArrayList previousPermissions = groupPtr->GetPermissions(contextProductId);
	const QByteArrayList previousUsers = groupPtr->GetOwnUsers();

	sdl::V1_0::imtauth::CGroupData groupData;
	if (arguments.input->group){
		groupData = *arguments.input->group;
	}

	// A stored group keeps its UUID: the editor sends the ID of its own representation.
	if (groupData.id && groupPtr->GetObjectUuid().isEmpty()){
		groupPtr->SetObjectUuid(*groupData.id);
	}
	if (groupData.name){
		groupPtr->SetName(*groupData.name);
	}
	if (groupData.description){
		groupPtr->SetDescription(*groupData.description);
	}

	if (groupData.users){
		groupPtr->SetUsers(CAssignmentCollector::GetDirectIds(groupData.users));
	}

	if (groupData.parentGroups){
		// The other groups refer to the stored group by its object ID, its UUID can differ
		const QByteArray storedGroupId = imtdoc::GetDocumentObjectId(*m_documentManagerCompPtr, workspaceId, documentId);
		const QByteArray objectId = storedGroupId.isEmpty() ? groupPtr->GetObjectUuid() : storedGroupId;

		// Replace parent groups: remove current and add new.
		imtauth::IUserGroupInfo::GroupIds currentParents = groupPtr->GetParentGroups();
		for (const QByteArray& parentGroupId : currentParents){
			groupPtr->RemoveParentGroup(parentGroupId);
		}
		for (const QByteArray& parentGroupId : CAssignmentCollector::GetDirectIds(groupData.parentGroups)){
			if (imtauth::CreatesGroupCycle(groupPtr->GetUserGroupProvider(), objectId, parentGroupId)){
				QString parentGroupName = QString::fromUtf8(parentGroupId);
				if (groupPtr->GetUserGroupProvider() != nullptr){
					imtauth::IUserGroupInfoSharedPtr parentGroupPtr = groupPtr->GetUserGroupProvider()->GetUserGroup(parentGroupId);
					if (parentGroupPtr.IsValid()){
						parentGroupName = parentGroupPtr->GetName();
					}
				}
				errorMessage = QStringLiteral("Group '%1' cannot be a parent group: it would create a cycle").arg(parentGroupName);
				return response;
			}
			groupPtr->AddParentGroup(parentGroupId);
		}
	}

	if (groupData.roles && groupData.productId){
		QByteArray productId = *groupData.productId;
		const QByteArrayList roleIds = CAssignmentCollector::GetDirectIds(groupData.roles);
		if (!CheckAdministeredProduct(gqlRequest.GetRequestContext(), productId, errorMessage)
					|| !CheckRolesOfProduct(groupPtr->GetRoleProvider(), roleIds, productId, errorMessage)){
			return response;
		}
		groupPtr->SetRoles(productId, roleIds);
	}

	// New members get all permissions of the group, the others only what the change adds
	const bool hasNewUsers = HasNewGroupMembers(previousUsers, groupPtr->GetOwnUsers());
	if (hasNewUsers &&!CheckGroupGrantsInOtherProducts(gqlRequest.GetRequestContext(), *groupPtr, errorMessage)){
		return response;
	}
	if (!CheckGrantedPermissions(gqlRequest.GetRequestContext(), hasNewUsers ? QByteArrayList() : previousPermissions, groupPtr->GetPermissions(contextProductId), errorMessage)){
		return response;
	}

	// The system of a group is never taken from the client: a group without a system is internal.
	if (groupPtr->GetSystemInfos().isEmpty()){
		groupPtr->AddToSystem(imtauth::IUserGroupInfo::SystemInfo());
	}

	if (m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, *documentPtr) != imtdoc::IDocumentService::OS_OK){
		errorMessage = QStringLiteral("Unable to update document data. Error: SetDocumentData failed");
		response.message = errorMessage;
		return response;
	}

	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Success;

	return response;
}


} // namespace imtauthgql
