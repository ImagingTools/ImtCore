// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/ServerInstanceRepresentation.h>


// ImtCore includes
#include <imtauth/IPersonalAccessToken.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ServerTokens.h>


namespace imtauthgql
{


namespace
{


QString ToIsoText(const QDateTime& time)
{
	return time.isValid() ? time.toString(Qt::ISODate) : QString();
}


} // namespace


void CreateServerInstanceRepresentation(
			const QByteArray& instanceId,
			const imtauth::IServerInstance& instance,
			const imtauth::IPersonalAccessTokenManager& tokenManager,
			sdl::V1_0::imtauth::CServerInstance& representation)
{
	representation.id = instanceId;
	representation.productId = instance.GetProductId();
	representation.clientProductId = instance.GetClientProductId();
	representation.instanceName = instance.GetInstanceName();
	representation.productName = instance.GetProductName();
	representation.productVersion = instance.GetProductVersion();
	representation.hostName = instance.GetHostName();
	representation.lastHostName = instance.GetLastHostName();
	representation.status = imtauth::ToString(instance.GetStatus());
	representation.verificationCode = imtauth::GetVerificationCode(instance.GetSecretHash());
	representation.scopes.Emplace().FromList(instance.GetScopes());
	representation.firstSeenAt = ToIsoText(instance.GetFirstSeenAt());
	representation.lastSeenAt = ToIsoText(instance.GetLastSeenAt());

	if (!instance.GetTokenId().isEmpty()){
		const imtauth::IPersonalAccessTokenSharedPtr tokenPtr = tokenManager.GetToken(instance.GetTokenId());
		if (tokenPtr.IsValid() && !tokenPtr->IsRevoked()){
			representation.tokenCreatedAt = ToIsoText(tokenPtr->GetCreatedAt());
			representation.tokenLastUsedAt = ToIsoText(tokenPtr->GetLastUsedAt());
		}
	}
}


} // namespace imtauthgql


