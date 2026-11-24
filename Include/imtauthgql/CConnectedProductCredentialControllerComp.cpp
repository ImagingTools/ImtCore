// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CConnectedProductCredentialControllerComp.h>


// ImtCore includes
#include <imtauth/IConnectedProduct.h>
#include <imtauthgql/imtauthgql.h>
#include <imtgql/IGqlContext.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ConnectedProductCredentials.h>


namespace imtauthgql
{


// protected methods

// reimplemented (sdl::V1_0::imtauth::CConnectedProductCredentialsGqlHandlerCompBase)

sdl::V1_0::imtauth::CRevealConnectedProductCredentialPayload CConnectedProductCredentialControllerComp::OnRevealConnectedProductCredential(
			const sdl::V1_0::imtauth::CRevealConnectedProductCredentialGqlRequest& revealRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CRevealConnectedProductCredentialPayload response;

	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const QByteArray userId = contextPtr != nullptr ? contextPtr->GetUserId() : QByteArray();
	if (!IsSuperuserSessionRequest(gqlRequest)){
		errorMessage = QStringLiteral("Permission denied: only a superuser may view the passwords of installed products");
		SendWarningMessage(
					0,
					QStringLiteral("Credential disclosure refused for user '%1'").arg(QString::fromUtf8(userId)),
					"CConnectedProductCredentialControllerComp");

		return response;
	}

	const auto arguments = revealRequest.GetRequestedArguments();
	const QByteArray objectId = (arguments.input && arguments.input->productId) ? QByteArray(*arguments.input->productId) : QByteArray();
	const QByteArray credentialId = (arguments.input && arguments.input->credentialId) ? QByteArray(*arguments.input->credentialId) : QByteArray();

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IConnectedProduct* productPtr = nullptr;
	if (!objectId.isEmpty() && m_productCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		productPtr = dynamic_cast<const imtauth::IConnectedProduct*>(dataPtr.GetPtr());
	}

	if (productPtr == nullptr){
		errorMessage = QStringLiteral("Installed product not found");

		return response;
	}

	for (const imtauth::IConnectedProduct::Credential& credential : productPtr->GetCredentials()){
		if (credential.id != credentialId){
			continue;
		}

		QByteArray password;
		if (!credential.protectedPassword.isEmpty()){
			if (!m_secretProtectorCompPtr.IsValid()
						|| !m_secretProtectorCompPtr->Unprotect(QByteArray::fromBase64(credential.protectedPassword), password)){
				errorMessage = QStringLiteral("Unable to decrypt the stored password");
				SendErrorMessage(0, errorMessage, "CConnectedProductCredentialControllerComp");

				return response;
			}
		}

		// Audit record: who disclosed which credential; the secret itself is never logged
		SendInfoMessage(
					0,
					QStringLiteral("User '%1' disclosed credential '%2' (%3) of installed product '%4'")
								.arg(QString::fromUtf8(userId),
									 credential.title,
									 QString::fromUtf8(credentialId),
									 QString::fromUtf8(productPtr->GetProductId())),
					"CConnectedProductCredentialControllerComp");

		response.password = QString::fromUtf8(password);

		return response;
	}

	errorMessage = QStringLiteral("Credential not found");

	return response;
}


} // namespace imtauthgql
