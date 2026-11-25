// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IConnectedProductStatusProvider.h>
#include <imtauth/IServerEnrollmentStore.h>
#include <imtbase/IObjectCollection.h>
#include <imtcrypt/ISecretProtector.h>
#include <imtdoc/IDocumentService.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ConnectedProductCollectionDocumentService_fwd.h>


namespace imtauthgql
{


/**
	Representation of the working copy of a catalog entry of a product.
	Available to a superuser and to a user holding one of ReadPermissions (reading) or WritePermissions (changing);
	without these permissions to a superuser only.
*/
class CConnectedProductCollectionDocumentServiceComp:
			public sdl::V1_0::imtauth::CConnectedProductCollectionDocumentServiceGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CConnectedProductCollectionDocumentServiceGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CConnectedProductCollectionDocumentServiceComp)
		I_ASSIGN(m_documentManagerCompPtr, "CollectionDocumentService", "Collection document manager", false, "CollectionDocumentService");
		I_ASSIGN(m_enrollmentStoreCompPtr, "EnrollmentStore", "Servers that asked to be connected: they tell the product and the client ID of an entry", false, "EnrollmentStore");
		I_ASSIGN(m_statusProviderCompPtr, "ConnectionStatusProvider", "Tells whether the server of a product is connected over a WebSocket", false, "ConnectionStatusProvider");
		I_ASSIGN(m_secretProtectorCompPtr, "SecretProtector", "Protection of the stored credential passwords; without it no password can be stored", false, "SecretProtector");
		I_ASSIGN_MULTI_0(m_readPermissionsAttrPtr, "ReadPermissions", "Any of them allows a user to read a product entry; without them only a superuser reads it", false);
		I_ASSIGN_MULTI_0(m_writePermissionsAttrPtr, "WritePermissions", "Any of them allows a user to change a product entry; without them only a superuser changes it", false);
	I_END_COMPONENT

protected:
	// reimplemented (CConnectedProductCollectionDocumentServiceGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CConnectedProductData OnGetConnectedProductRepresentation(
				const sdl::V1_0::imtauth::CGetConnectedProductRepresentationGqlRequest& getRepresentationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtbase::CDocumentOperationStatus OnUpdateConnectedProductFromRepresentation(
				const sdl::V1_0::imtauth::CUpdateConnectedProductFromRepresentationGqlRequest& updateRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	bool HasAnyPermission(const ::imtgql::CGqlRequest& gqlRequest, const QByteArrayList& permissions) const;

private:
	I_MULTIATTR(QByteArray, m_readPermissionsAttrPtr);
	I_MULTIATTR(QByteArray, m_writePermissionsAttrPtr);
	I_REF(imtdoc::IDocumentService, m_documentManagerCompPtr);
	I_REF(imtauth::IServerEnrollmentStore, m_enrollmentStoreCompPtr);
	I_REF(imtauth::IConnectedProductStatusProvider, m_statusProviderCompPtr);
	I_REF(imtcrypt::ISecretProtector, m_secretProtectorCompPtr);
};


} // namespace imtauthgql
