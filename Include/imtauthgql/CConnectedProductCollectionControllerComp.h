// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ImtCore includes
#include <imtauth/IClientProductCatalog.h>
#include <imtauth/IConnectedProduct.h>
#include <imtauth/IConnectedProductStatusProvider.h>
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtauth/IServerEnrollmentStore.h>
#include <imtbase/IObjectCollection.h>
#include <imtcrypt/ISecretProtector.h>
#include <imtlic/IProductInfo.h>
#include <imtservergql/CObjectCollectionControllerCompBase.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ConnectedProducts_fwd.h>


namespace imtauthgql
{


/**
	The catalog of the products connected to the authorization server.
	A superuser session may do everything. With CommandPermissions and PermissionChecker set, the permissions
	of a user decide on each command; otherwise a user holding ListPermissionId may only read the list (with its headers).
*/
class CConnectedProductCollectionControllerComp: public sdl::V1_0::imtauth::CConnectedProductCollectionControllerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CConnectedProductCollectionControllerCompBase BaseClass;

	I_BEGIN_COMPONENT(CConnectedProductCollectionControllerComp);
		I_ASSIGN(m_productFactCompPtr, "ProductFactory", "Factory of the catalog entries", true, "ProductFactory");
		I_ASSIGN(m_tokenManagerCompPtr, "PersonalAccessTokenManager", "Revokes the tokens of a removed product", true, "PersonalAccessTokenManager");
		I_ASSIGN(m_snapshotCollectionCompPtr, "SnapshotCollection", "Published permission trees, they give the version of a product", false, "SnapshotCollection");
		I_ASSIGN(m_ownProductCompPtr, "OwnProduct", "This server in its own catalog: the entry is created with the first request and cannot be removed", false, "OwnProduct");
		I_ASSIGN(m_clientProductCatalogCompPtr, "ClientProductCatalog", "Adds this server to its own catalog", false, "ClientProductCatalog");
		I_ASSIGN(m_enrollmentStoreCompPtr, "EnrollmentStore", "Servers that asked to be connected: a pending or rejected one is shown so", false, "EnrollmentStore");
		I_ASSIGN(m_statusProviderCompPtr, "ConnectionStatusProvider", "Tells whether the server of a product is connected over a WebSocket; without it the use of the token tells", false, "ConnectionStatusProvider");
		I_ASSIGN(m_secretProtectorCompPtr, "SecretProtector", "Protection of the stored credential passwords; without it no password can be stored", false, "SecretProtector");
		I_ASSIGN(m_listPermissionIdAttrPtr, "ListPermissionId", "Permission allowing a user to read the list of the products, e.g. to choose one; without it only a superuser reads it", false, "");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CConnectedProductCollectionControllerCompBase)
	virtual bool CreateRepresentationFromObject(
				const imtbase::IObjectCollectionIterator& objectCollectionIterator,
				const sdl::V1_0::imtauth::CConnectedProductsListGqlRequest& listRequest,
				sdl::V1_0::imtauth::CConnectedProductItemData& representationObject,
				QString& errorMessage) const override;
	virtual istd::IChangeableUniquePtr CreateObjectFromRepresentation(
				const sdl::V1_0::imtauth::CConnectedProductData& representation,
				QByteArray& newObjectId,
				QString& errorMessage) const override;
	virtual bool CreateRepresentationFromObject(
				const istd::IChangeable& data,
				const sdl::V1_0::imtauth::CConnectedProductItemGqlRequest& itemRequest,
				sdl::V1_0::imtauth::CConnectedProductData& representationPayload,
				QString& errorMessage) const override;
	virtual bool UpdateObjectFromRepresentationRequest(
				const ::imtgql::CGqlRequest& rawGqlRequest,
				const sdl::V1_0::imtauth::CConnectedProductUpdateGqlRequest& updateRequest,
				istd::IChangeable& object,
				QString& errorMessage) const override;

	// reimplemented (imtservergql::CObjectCollectionControllerCompBase)
	virtual bool OnBeforeRemoveElements(const QByteArrayList& elementIds, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

	// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)
	virtual bool CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;
	virtual QJsonObject CreateInternalResponse(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

private:
	void EnsureOwnProduct() const;
	imtauth::IConnectedProductUniquePtr CreateProductEntry(
				const QByteArray& objectId,
				const QByteArray& productId,
				const QString& name,
				const QString& description) const;
	QString GetPublishedVersion(const QByteArray& productId) const;
	QByteArray GetOwnProductId() const;
	void FillServerState(
				const QByteArray& productId,
				const sdl::V1_0::imtauth::CConnectedProductsListGqlRequest& listRequest,
				sdl::V1_0::imtauth::CConnectedProductItemData& representationObject) const;

private:
	I_REF(imtbase::IObjectCollection, m_snapshotCollectionCompPtr);
	I_REF(imtlic::IProductInfo, m_ownProductCompPtr);
	I_REF(imtauth::IClientProductCatalog, m_clientProductCatalogCompPtr);
	I_REF(imtauth::IServerEnrollmentStore, m_enrollmentStoreCompPtr);
	I_REF(imtauth::IConnectedProductStatusProvider, m_statusProviderCompPtr);
	I_REF(imtcrypt::ISecretProtector, m_secretProtectorCompPtr);
	I_ATTR(QByteArray, m_listPermissionIdAttrPtr);

	mutable QMutex m_ownProductMutex;
	mutable bool m_isOwnProductEnsured = false;

	I_FACT(imtauth::IConnectedProduct, m_productFactCompPtr);
	I_REF(imtauth::IPersonalAccessTokenManager, m_tokenManagerCompPtr);
};


} // namespace imtauthgql
