// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IPersonalAccessTokenManager.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens_fwd.h>


namespace imtauthgql
{


/**
	The servers of products that registered themselves, as the collection "ServerInstances" (command ServerInstancesList).
	Only listed: they are authorized, rejected and removed by imtauthgql::CServerTokenControllerComp. Available to a superuser only.
*/
class CServerInstanceCollectionControllerComp: public sdl::V1_0::imtauth::CServerInstanceEntryCollectionControllerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CServerInstanceEntryCollectionControllerCompBase BaseClass;

	I_BEGIN_COMPONENT(CServerInstanceCollectionControllerComp);
		I_ASSIGN(m_tokenManagerCompPtr, "PersonalAccessTokenManager", "Tokens of the servers, for the time of their last use", true, "PersonalAccessTokenManager");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CServerInstanceEntryCollectionControllerCompBase)
	virtual bool CreateRepresentationFromObject(
				const imtbase::IObjectCollectionIterator& objectCollectionIterator,
				const sdl::V1_0::imtauth::CServerInstancesListGqlRequest& listRequest,
				sdl::V1_0::imtauth::CServerInstance& representationObject,
				QString& errorMessage) const override;

	// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)
	virtual bool CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

private:
	I_REF(imtauth::IPersonalAccessTokenManager, m_tokenManagerCompPtr);
};


} // namespace imtauthgql


