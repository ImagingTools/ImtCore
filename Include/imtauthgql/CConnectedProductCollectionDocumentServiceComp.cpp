// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CConnectedProductCollectionDocumentServiceComp.h>


// ImtCore includes
#include <imtauth/CConnectedProduct.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/CConnectedProductRepresentation.h>
#include <imtauth/imtauth.h>
#include <imtdoc/imtdoc.h>
#include <imtservergql/imtservergql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ConnectedProductCollectionDocumentService.h>


namespace imtauthgql
{


// reimplemented (CConnectedProductCollectionDocumentServiceGqlHandlerCompBase)

sdl::V1_0::imtauth::CConnectedProductData CConnectedProductCollectionDocumentServiceComp::OnGetConnectedProductRepresentation(
			const sdl::V1_0::imtauth::CGetConnectedProductRepresentationGqlRequest& getRepresentationRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CConnectedProductData response;

	QByteArrayList permissions;
	for (int i = 0; i < m_readPermissionsAttrPtr.GetCount(); ++i){
		permissions.append(m_readPermissionsAttrPtr[i]);
	}
	// Who may change an entry reads it as well
	for (int i = 0; i < m_writePermissionsAttrPtr.GetCount(); ++i){
		permissions.append(m_writePermissionsAttrPtr[i]);
	}

	if (!IsSuperuserRequest(gqlRequest) && !HasAnyPermission(gqlRequest, permissions)){
		errorMessage = QStringLiteral("Permission denied: the product entry may not be read");

		return response;
	}

	const auto arguments = getRepresentationRequest.GetRequestedArguments();
	const QByteArray documentId = arguments.input && arguments.input->id ? QByteArray(*arguments.input->id) : QByteArray();

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(GetUserId(gqlRequest), documentId, documentPtr);
	const imtauth::CIdentifiableConnectedProduct* productPtr = dynamic_cast<const imtauth::CIdentifiableConnectedProduct*>(documentPtr.GetPtr());
	if (productPtr == nullptr){
		errorMessage = QStringLiteral("Document not found");

		return response;
	}

	response.id = productPtr->GetObjectUuid();
	response.productId = productPtr->GetProductId();
	response.name = productPtr->GetProductName();
	response.description = productPtr->GetProductDescription();
	CConnectedProductRepresentation::FillRepresentation(*productPtr, m_enrollmentStoreCompPtr.GetPtr(), m_statusProviderCompPtr.GetPtr(), response);

	return response;
}


sdl::V1_0::imtbase::CDocumentOperationStatus CConnectedProductCollectionDocumentServiceComp::OnUpdateConnectedProductFromRepresentation(
			const sdl::V1_0::imtauth::CUpdateConnectedProductFromRepresentationGqlRequest& updateRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CDocumentOperationStatus response;
	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Failed;

	QByteArrayList permissions;
	for (int i = 0; i < m_writePermissionsAttrPtr.GetCount(); ++i){
		permissions.append(m_writePermissionsAttrPtr[i]);
	}

	if (!IsSuperuserRequest(gqlRequest) && !HasAnyPermission(gqlRequest, permissions)){
		errorMessage = QStringLiteral("Permission denied: the product entry may not be changed");

		return response;
	}

	const auto arguments = updateRequest.GetRequestedArguments();
	if (!arguments.input.has_value() || !arguments.input->documentId){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;

		return response;
	}

	const QByteArray documentId = *arguments.input->documentId;
	const QByteArray userLogin = GetUserId(gqlRequest);

	istd::IChangeableSharedPtr documentPtr;
	m_documentManagerCompPtr->GetDocumentData(userLogin, documentId, documentPtr);
	imtauth::CIdentifiableConnectedProduct* productPtr = dynamic_cast<imtauth::CIdentifiableConnectedProduct*>(documentPtr.GetPtr());
	if (productPtr == nullptr){
		response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::InvalidDocumentId;

		return response;
	}

	sdl::V1_0::imtauth::CConnectedProductData data;
	if (arguments.input->product){
		data = *arguments.input->product;
	}

	if (data.id && productPtr->GetObjectUuid().isEmpty()){
		productPtr->SetObjectUuid(*data.id);
	}
	if (data.productId){
		// The tokens, the roles and the permission tree refer to a stored product by this ID
		if (productPtr->GetProductId() != *data.productId && imtdoc::IsDocumentStored(*m_documentManagerCompPtr, userLogin, documentId)){
			errorMessage = QStringLiteral("The product ID cannot be changed");

			return response;
		}
		productPtr->SetProductId(*data.productId);
	}
	if (data.name){
		productPtr->SetProductName(*data.name);
	}
	if (productPtr->GetProductName().isEmpty()){
		// An installed product is named by its catalog ID <ProductId>-<ClientId>
		productPtr->SetProductName(QString::fromUtf8(productPtr->GetProductId()));
	}
	if (data.description){
		productPtr->SetProductDescription(*data.description);
	}
	if (!CConnectedProductRepresentation::ApplyRepresentation(data, m_secretProtectorCompPtr.GetPtr(), *productPtr, errorMessage)){
		return response;
	}

	if (m_documentManagerCompPtr->SetDocumentData(userLogin, documentId, *documentPtr) != imtdoc::IDocumentService::OS_OK){
		errorMessage = QStringLiteral("Unable to update document data. Error: SetDocumentData failed");

		return response;
	}

	response.status = sdl::V1_0::imtbase::EDocumentOperationStatus::Success;

	return response;
}


// private methods

bool CConnectedProductCollectionDocumentServiceComp::HasAnyPermission(const ::imtgql::CGqlRequest& gqlRequest, const QByteArrayList& permissions) const
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (contextPtr == nullptr || contextPtr->GetUserInfo() == nullptr){
		return false;
	}

	const auto userPermissions = imtservergql::GetUserPermissions(*contextPtr);
	for (const QByteArray& permission : permissions){
		if (imtauth::HasPermission(userPermissions, permission)){
			return true;
		}
	}

	return false;
}


} // namespace imtauthgql
