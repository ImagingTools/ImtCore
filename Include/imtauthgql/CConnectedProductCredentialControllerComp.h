// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtcrypt/ISecretProtector.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ConnectedProductCredentials_fwd.h>


namespace imtauthgql
{


/**
	Discloses a stored credential password of an installed product to a superuser; every disclosure is logged.
*/
class CConnectedProductCredentialControllerComp: public sdl::V1_0::imtauth::CConnectedProductCredentialsGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CConnectedProductCredentialsGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CConnectedProductCredentialControllerComp);
		I_ASSIGN(m_productCollectionCompPtr, "ProductCollection", "Catalog of the connected products", true, "ProductCollection");
		I_ASSIGN(m_secretProtectorCompPtr, "SecretProtector", "Protection of the stored credential passwords", false, "SecretProtector");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CConnectedProductCredentialsGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CRevealConnectedProductCredentialPayload OnRevealConnectedProductCredential(
				const sdl::V1_0::imtauth::CRevealConnectedProductCredentialGqlRequest& revealRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

private:
	I_REF(imtbase::IObjectCollection, m_productCollectionCompPtr);
	I_REF(imtcrypt::ISecretProtector, m_secretProtectorCompPtr);
};


} // namespace imtauthgql
