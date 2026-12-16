// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CExternalFrontchannelLogoutServletComp.h>


// ImtCore includes
#include <imtrest/CHttpRequest.h>
#include <imtrest/CHttpResponse.h>
#include <imtrest/IProtocolEngine.h>
#include <imtauthgql/CExternalLoginCallbackServletComp.h>


namespace imtauthgql
{


// public static methods

QByteArray CExternalFrontchannelLogoutServletComp::GetCookie(const QByteArray& cookieHeader, const QByteArray& name)
{
	const QList<QByteArray> cookies = cookieHeader.split(';');
	for (const QByteArray& cookie : cookies){
		const QByteArray trimmedCookie = cookie.trimmed();
		const qsizetype separator = trimmedCookie.indexOf('=');
		if (separator > 0 && trimmedCookie.left(separator).trimmed() == name){
			return trimmedCookie.mid(separator + 1).trimmed();
		}
	}

	return QByteArray();
}


// protected methods

// reimplemented (imtrest::CHttpServletCompBase)

imtrest::ConstResponsePtr CExternalFrontchannelLogoutServletComp::OnGet(
			const QByteArray& /*commandId*/,
			const imtrest::IRequest::CommandParams& commandParams,
			const HeadersMap& /*headers*/,
			const imtrest::CHttpRequest& request) const
{
	const QByteArray browserKey = GetCookie(request.GetHeaderValue(QByteArrayLiteral("cookie")), CExternalLoginCallbackServletComp::s_browserCookieName);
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

imtrest::ConstResponsePtr CExternalFrontchannelLogoutServletComp::CreateResponse(bool isBrowserKeySent, const imtrest::CHttpRequest& request) const
{
	imtrest::ConstResponsePtr responsePtr(request.GetProtocolEngine().CreateResponse(
				request,
				imtrest::IProtocolEngine::SC_OK,
				QByteArrayLiteral("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Signed out</title></head><body></body></html>"),
				QByteArrayLiteral("text/html; charset=utf-8")).PopInterfacePtr());

	imtrest::CHttpResponse* httpResponsePtr = dynamic_cast<imtrest::CHttpResponse*>(const_cast<imtrest::IResponse*>(responsePtr.GetPtr()));
	if (httpResponsePtr != nullptr){
		imtrest::IResponse::Headers headers = httpResponsePtr->GetHeaders();
		headers.insert(QByteArrayLiteral("Cache-Control"), QByteArrayLiteral("no-store"));

		// The page runs nothing; it must stay framable by the provider
		headers.insert(QByteArrayLiteral("Content-Security-Policy"), QByteArrayLiteral("default-src 'none'"));

		if (isBrowserKeySent){
			headers.insert(
						QByteArrayLiteral("Set-Cookie"),
						CExternalLoginCallbackServletComp::s_browserCookieName + QByteArrayLiteral("=; Path=/; Max-Age=0; Secure; HttpOnly; SameSite=None"));
		}

		httpResponsePtr->SetHeaders(headers);
	}

	return responsePtr;
}


} // namespace imtauthgql


