// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CExternalFrontchannelLogoutServletComp.h>


// ImtCore includes
#include <imtauth/ExternalHttp.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/IProtocolEngine.h>


namespace imtauthgql
{


// protected methods

// reimplemented (imtrest::CHttpServletCompBase)

imthttp::ConstResponsePtr CExternalFrontchannelLogoutServletComp::OnGet(
			const QByteArray& /*commandId*/,
			const imthttp::IRequest::CommandParams& commandParams,
			const HeadersMap& /*headers*/,
			const imthttp::CHttpRequest& request) const
{
	const QByteArray browserKey = imtauth::ExternalHttp::ReadCookie(request.GetHeaderValue(QByteArrayLiteral("cookie")), imtauth::ExternalHttp::GetBrowserKeyCookieName());
	const QString issuer = QString::fromUtf8(commandParams.value(QByteArrayLiteral("iss")));
	const QString providerSessionId = QString::fromUtf8(commandParams.value(QByteArrayLiteral("sid")));

	if (!browserKey.isEmpty() || (!issuer.isEmpty() && !providerSessionId.isEmpty())){
		QByteArrayList sessionIds;
		QString errorMessage;
		if (!m_externalLoginControllerCompPtr->HandleFrontchannelLogout(browserKey, issuer, providerSessionId, sessionIds, errorMessage)){
			SendErrorMessage(0, QStringLiteral("A front-channel logout could not be completed: %1").arg(errorMessage));
		}

		for (const QByteArray& sessionId : std::as_const(sessionIds)){
			if (!m_jwtSessionControllerCompPtr->RemoveSession(sessionId)){
				SendErrorMessage(0, QStringLiteral("The session '%1' ended at the provider could not be removed").arg(QString::fromUtf8(sessionId)));
			}
		}
	}

	return CreateResponse(!browserKey.isEmpty(), request);
}


// private methods

imthttp::ConstResponsePtr CExternalFrontchannelLogoutServletComp::CreateResponse(bool isBrowserKeySent, const imthttp::CHttpRequest& request) const
{
	imthttp::ConstResponsePtr responsePtr(request.GetProtocolEngine().CreateResponse(
				request,
				imthttp::IProtocolEngine::SC_OK,
				QByteArrayLiteral("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Signed out</title></head><body></body></html>"),
				QByteArrayLiteral("text/html; charset=utf-8")).PopInterfacePtr());

	imthttp::CHttpResponse* httpResponsePtr = dynamic_cast<imthttp::CHttpResponse*>(const_cast<imthttp::IResponse*>(responsePtr.GetPtr()));
	if (httpResponsePtr != nullptr){
		imthttp::IResponse::Headers headers = httpResponsePtr->GetHeaders();
		headers.insert(QByteArrayLiteral("Cache-Control"), QByteArrayLiteral("no-store"));

		// The page runs nothing; it must stay framable by the provider
		headers.insert(QByteArrayLiteral("Content-Security-Policy"), QByteArrayLiteral("default-src 'none'"));

		if (isBrowserKeySent){
			headers.insert(
						QByteArrayLiteral("Set-Cookie"),
						imtauth::ExternalHttp::GetBrowserKeyCookieName() + QByteArrayLiteral("=; Path=/; Max-Age=0; Secure; HttpOnly; SameSite=None"));
		}

		httpResponsePtr->SetHeaders(headers);
	}

	return responsePtr;
}


} // namespace imtauthgql


