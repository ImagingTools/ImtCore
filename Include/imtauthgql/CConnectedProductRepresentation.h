// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IConnectedProduct.h>
#include <imtauth/IConnectedProductStatusProvider.h>
#include <imtauth/IServerEnrollmentStore.h>
#include <imtcrypt/ISecretProtector.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ConnectedProducts_fwd.h>


namespace imtauthgql
{


/**
	The installation data of a connected product in its GraphQL representation, shared by the collection and the document service.
*/
class CConnectedProductRepresentation
{
public:
	/**
		The product and the installation the catalog ID <ProductId>-<ClientId> is made of; the product ID has no dash.
	*/
	static void SplitCatalogId(
				const QByteArray& catalogId,
				const imtauth::IServerEnrollmentStore* enrollmentStorePtr,
				QByteArray& productId,
				QByteArray& clientId);

	/**
		The state of the connection of the server of the product: Online, Offline or Never connected.
	*/
	static QString GetConnectionStatus(const QByteArray& catalogId, const imtauth::IConnectedProductStatusProvider* statusProviderPtr, bool* isOnlinePtr = nullptr);
	static QString GetLastConnectedAt(const QByteArray& catalogId, const imtauth::IConnectedProductStatusProvider* statusProviderPtr);

	/**
		Fill the installation data; passwords are never returned, only whether one is stored.
	*/
	static void FillRepresentation(
				const imtauth::IConnectedProduct& product,
				const imtauth::IServerEnrollmentStore* enrollmentStorePtr,
				const imtauth::IConnectedProductStatusProvider* statusProviderPtr,
				sdl::V1_0::imtauth::CConnectedProductData& representation);

	/**
		Apply the installation data. A missing list keeps the stored one; an empty password keeps the stored password.
	*/
	static bool ApplyRepresentation(
				const sdl::V1_0::imtauth::CConnectedProductData& representation,
				const imtcrypt::ISecretProtector* secretProtectorPtr,
				imtauth::IConnectedProduct& product,
				QString& errorMessage);

	static QString GetAttachmentUrl(const imtauth::IConnectedProduct::Attachment& attachment);
};


} // namespace imtauthgql
