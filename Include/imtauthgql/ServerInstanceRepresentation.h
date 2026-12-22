// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ImtCore includes
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtauth/IServerInstance.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens_fwd.h>


namespace imtauthgql
{


/**
	The registered server as the administrator sees it. The times of its token are given only while the token works.
*/
void CreateServerInstanceRepresentation(
			const QByteArray& instanceId,
			const imtauth::IServerInstance& instance,
			const imtauth::IPersonalAccessTokenManager& tokenManager,
			sdl::V1_0::imtauth::CServerInstance& representation);


} // namespace imtauthgql


