// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/COperationContextControllerComp.h>


// ImtCore includes
#include <imtbase/COperationContext.h>
#include <imtbase/imtbase.h>
#include <imtbase/UpdateRevisionBase.h>
#include <imtauth/CUserInfo.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/CCurrentGqlRequest.h>
#include <imtgql/IGqlRequestProvider.h>
#include <imtgql/imtgql.h>


namespace imtservergql
{


// protected methods

// reimplemented (imtbase::IOperationContextController)

imtbase::IOperationContext* COperationContextControllerComp::CreateOperationContext(
			const QByteArray& operationTypeId,
			const QByteArray& objectId,
			const istd::IChangeable* objectPtr,
			const iprm::IParamsSet* paramsPtr)
{
	// A server-side caller (assistant, MCP) calls the handlers with its own request: the servlet only knows the outer one
	const imtgql::IGqlRequest* gqlRequestPtr = imtgql::CCurrentGqlRequest::Get();
	if (gqlRequestPtr == nullptr){
		imtgql::IGqlRequestProvider* gqlRequestProviderPtr = QueryInterface<imtgql::IGqlRequestProvider>(this);
		if (gqlRequestProviderPtr != nullptr){
			gqlRequestPtr = gqlRequestProviderPtr->GetGqlRequest();
		}
	}

	if (gqlRequestPtr == nullptr){
		SendErrorMessage(0, QStringLiteral("Unable to create operation context. Error: GraphQL request invalid"), "COperationContextControllerComp");

		return nullptr;
	}

	const imtgql::IGqlContext* requestContextPtr = gqlRequestPtr->GetRequestContext();
	if (requestContextPtr == nullptr){
		SendErrorMessage(0, QStringLiteral("Unable to create operation context. Error: GraphQL context is invalid"), "COperationContextControllerComp");

		return nullptr;
	}

	imtbase::IOperationContext::IdentifableObjectInfo objectInfo;

	// An unknown initiator must not suppress the change history, the entry is then just not attributed.
	const imtauth::CIdentifiableUserInfo* userInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(requestContextPtr->GetUserInfo());
	if (userInfoPtr != nullptr){
		objectInfo.id = userInfoPtr->GetObjectUuid();
		objectInfo.name = userInfoPtr->GetName();
	}
	else{
		SendWarningMessage(0, QStringLiteral("User info from GraphQL context is invalid, operation '%1' will not be attributed").arg(operationTypeId), "COperationContextControllerComp");
	}

	istd::TDelPtr<imtbase::COperationContext> operationContextPtr;
	operationContextPtr.SetPtr(new imtbase::COperationContext);

	operationContextPtr->SetOperationOwnerId(objectInfo);

	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	const QByteArray tenantId = imtgql::GetDataTenantId(*requestContextPtr, tenantType);
	operationContextPtr->SetTenantId(tenantId, tenantType);

	// Set only by server-side requests (the assistant); the context creators remove it from the requests of clients
	const QByteArray documentActionId = requestContextPtr->GetHeaders().value(imtbase::s_documentActionHeaderId);
	if (!documentActionId.isEmpty()){
		operationContextPtr->SetDocumentActionId(documentActionId);
	}

	if (m_documentChangeGeneratorCompPtr.IsValid()){
		imtbase::CObjectCollection* changeCollectionPtr = dynamic_cast<imtbase::CObjectCollection*>(operationContextPtr->GetChangesCollection());
		if (changeCollectionPtr == nullptr){
			SendErrorMessage(0, QStringLiteral("Unable to create operation context. Error: Change collection is invalid"), "COperationContextControllerComp");

			return nullptr;
		}

		// Read before the changes are generated: the collection refuses the update as a conflict if the object is changed
		// before it is stored, so the changes always describe the revision that the update replaces.
		if (operationTypeId == QByteArrayLiteral("Update")){
			imtbase::SetUpdateRevisionBase(m_documentChangeGeneratorCompPtr.GetPtr(), objectId, *operationContextPtr);
		}

		QString errorMessage;
		if (!m_documentChangeGeneratorCompPtr->GenerateDocumentChanges(operationTypeId, objectId, objectPtr, *changeCollectionPtr, errorMessage, paramsPtr)){
			SendWarningMessage(
				0,
				QStringLiteral("Unable to generate document changes for operation '%1' on object '%2'. '%3'")
							.arg(QString::fromUtf8(operationTypeId), QString::fromUtf8(objectId), errorMessage),
				"COperationContextControllerComp");
		}
	}

	return operationContextPtr.PopPtr();
}


} // namespace imtservergql

