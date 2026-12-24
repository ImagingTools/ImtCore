// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRoleCollectionDocumentServiceComp.h>


// Qt includes
#include <QUuid>

// ImtCore includes
#include <imtauth/CRole.h>
#include <imtauth/imtauth.h>
#include <imtauthgql/CAssignmentCollector.h>
#include <imtauthgql/imtauthgql.h>
#include <imtdoc/imtdoc.h>
#include <imtservergql/imtservergql.h>

// Generated includes
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/RoleCollectionDocumentService.h>


namespace imtauthgql
{


// protected methods

// reimplemented (CRoleCollectionDocumentServiceGqlHandlerCompBase)

sdl::V1_0::imtauth::CRoleData CRoleCollectionDocumentServiceComp::OnGetRoleRepresentation(
		const sdl::V1_0::imtauth::CGetRoleRepresentationGqlRequest& getRoleRepresentationRequest,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& errorMessage) const
{
	sdl::V1_0::imtauth::GetRoleRepresentationRequestArguments arguments = getRoleRepresentationRequest.GetRequestedArguments();
	QByteArray workspaceId = imtservergql::GetDocumentWorkspaceId(gqlRequest);

	QByteArray objectId;
	if (arguments.input && arguments.input->id){
		objectId = *arguments.input->id;
	}

	if (objectId.isEmpty()){
		errorMessage = QStringLiteral("Missing document ID");
		return sdl::V1_0::imtauth::CRoleData();
	}

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(workspaceId, objectId, documentPtr);
	if (!documentPtr.IsValid()){
		errorMessage = QStringLiteral("Document not found");
		return sdl::V1_0::imtauth::CRoleData();
	}

	const imtauth::CIdentifiableRoleInfo* rolePtr = dynamic_cast<const imtauth::CIdentifiableRoleInfo*>(documentPtr.GetPtr());
	if (rolePtr == nullptr){
		errorMessage = QStringLiteral("Invalid document type");
		return sdl::V1_0::imtauth::CRoleData();
	}

	// A new document has no product yet
	if (!rolePtr->GetProductId().isEmpty() && !CheckAdministeredProduct(gqlRequest.GetRequestContext(), rolePtr->GetProductId(), errorMessage)){
		return sdl::V1_0::imtauth::CRoleData();
	}

	sdl::V1_0::imtauth::CRoleData response;
	response.id = rolePtr->GetObjectUuid();
	response.name = rolePtr->GetRoleName();
	response.description = rolePtr->GetRoleDescription();
	response.roleId = rolePtr->GetRoleId();
	response.productId = rolePtr->GetProductId();
	response.isDefault = rolePtr->IsDefault();
	response.isGuest = rolePtr->IsGuest();

	CAssignmentCollector collector;
	collector.CollectRole(*rolePtr, rolePtr->GetObjectUuid(), nullptr);
	collector.FillRole(response);

	return response;
}


sdl::V1_0::imtbase::CDocumentOperationStatus CRoleCollectionDocumentServiceComp::OnUpdateRoleFromRepresentation(
		const sdl::V1_0::imtauth::CUpdateRoleFromRepresentationGqlRequest& updateRoleFromRepresentationRequest,
		const ::imtgql::CGqlRequest& gqlRequest,
		QString& errorMessage) const
{
	sdl::V1_0::imtauth::UpdateRoleFromRepresentationRequestArguments arguments = updateRoleFromRepresentationRequest.GetRequestedArguments();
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

	imtauth::CIdentifiableRoleInfo* rolePtr = dynamic_cast<imtauth::CIdentifiableRoleInfo*>(documentPtr.GetPtr());
	if (rolePtr == nullptr){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;
		return response;
	}

	// A new role gets its product from the editor; a stored one keeps the product it has, an empty one too
	const bool isStored = imtdoc::IsDocumentStored(*m_documentManagerCompPtr, workspaceId, documentId);
	if (isStored && !CheckAdministeredProduct(gqlRequest.GetRequestContext(), rolePtr->GetProductId(), errorMessage)){
		return response;
	}

	const QByteArrayList previousPermissions = rolePtr->GetPermissions();

	sdl::V1_0::imtauth::CRoleData roleData;
	if (arguments.input->role){
		roleData = *arguments.input->role;
	}

	// A stored role keeps its UUID: the editor sends the ID of its own representation.
	if (roleData.id && rolePtr->GetObjectUuid().isEmpty()){
		rolePtr->SetObjectUuid(*roleData.id);
	}
	if (roleData.name){
		rolePtr->SetRoleName(*roleData.name);
	}
	if (roleData.description){
		rolePtr->SetRoleDescription(*roleData.description);
	}
	if (roleData.roleId){
		rolePtr->SetRoleId(*roleData.roleId);
	}
	if (roleData.productId){
		if (isStored && rolePtr->GetProductId() != *roleData.productId){
			errorMessage = QStringLiteral("The product of a role cannot be changed");
			return response;
		}
		if (!CheckAdministeredProduct(gqlRequest.GetRequestContext(), *roleData.productId, errorMessage)){
			return response;
		}
		rolePtr->SetProductId(*roleData.productId);
	}
	if (roleData.isDefault){
		rolePtr->SetDefault(*roleData.isDefault);
	}
	if (roleData.isGuest){
		rolePtr->SetGuest(*roleData.isGuest);
	}

	if (roleData.parentRoles){
		// The other roles refer to the stored role by its object ID, its UUID can differ
		const QByteArray storedRoleId = imtdoc::GetDocumentObjectId(*m_documentManagerCompPtr, workspaceId, documentId);
		const QByteArray objectId = storedRoleId.isEmpty() ? rolePtr->GetObjectUuid() : storedRoleId;

		// Reset included roles to the new set: exclude current ones,
		// then include the new ones.
		QByteArrayList currentParents = rolePtr->GetIncludedRoles();
		for (const QByteArray& parentRoleId : currentParents){
			rolePtr->ExcludeRole(parentRoleId);
		}
		for (const QByteArray& parentRoleId : CAssignmentCollector::GetDirectIds(roleData.parentRoles)){
			if (imtauth::CreatesRoleCycle(rolePtr->GetParentRolesProvider(), objectId, parentRoleId)){
				QString parentRoleName = QString::fromUtf8(parentRoleId);
				if (rolePtr->GetParentRolesProvider() != nullptr){
					imtauth::IRoleUniquePtr parentRolePtr = rolePtr->GetParentRolesProvider()->GetRole(parentRoleId);
					if (parentRolePtr.IsValid()){
						parentRoleName = parentRolePtr->GetRoleName();
					}
				}
				errorMessage = QStringLiteral("Role '%1' cannot be a parent role: it would create a cycle").arg(parentRoleName);
				return response;
			}
			rolePtr->IncludeRole(parentRoleId);
		}
	}

	if (roleData.permissions){
		rolePtr->SetLocalPermissions(CAssignmentCollector::GetDirectIds(roleData.permissions));
	}

	if (!CheckAdministeredProduct(gqlRequest.GetRequestContext(), rolePtr->GetProductId(), errorMessage)
				|| !CheckGrantedPermissions(gqlRequest.GetRequestContext(), previousPermissions, rolePtr->GetPermissions(), errorMessage)){
		return response;
	}

	m_documentManagerCompPtr->SetDocumentData(workspaceId, documentId, *documentPtr);

	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Success;

	return response;
}


} // namespace imtauthgql
