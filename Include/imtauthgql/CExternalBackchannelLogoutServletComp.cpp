// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CExternalBackchannelLogoutServletComp.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUrlQuery>

// ImtCore includes
#include <imtrest/CHttpRequest.h>
#include <imtrest/CHttpResponse.h>
#include <imtrest/IProtocolEngine.h>


namespace imtauthgql
{


// protected methods

// reimplemented (imtrest::CHttpServletCompBase)

imtrest::ConstResponsePtr CExternalBackchannelLogoutServletComp::OnPost(
			const QByteArray& /*commandId*/,
			const imtrest::IRequest::CommandParams& /*commandParams*/,
			const HeadersMap& /*headers*/,
			const imtrest::CHttpRequest& request) const
{
	// application/x-www-form-urlencoded: '+' encodes a space; a JWT contains neither
	QByteArray body = request.GetBody();
	body.replace('+', ' ');

	const QUrlQuery query(QString::fromUtf8(body));
	const QByteArray logoutToken = query.queryItemValue(QStringLiteral("logout_token"), QUrl::FullyDecoded).toUtf8();
	if (logoutToken.isEmpty()){
		return CreateResponse(false, QStringLiteral("The request carries no logout token"), request);
	}

	QByteArrayList sessionIds;
	QString errorMessage;
	if (!m_externalLoginControllerCompPtr->HandleBackchannelLogout(logoutToken, sessionIds, errorMessage)){
		SendWarningMessage(0, QStringLiteral("A back-channel logout was refused: %1").arg(errorMessage));

		return CreateResponse(false, errorMessage, request);
	}

	// The token is used up: a session that cannot be removed now is reported, the provider would not send it again
	bool isComplete = true;
	for (const QByteArray& sessionId : std::as_const(sessionIds)){
		if (!m_jwtSessionControllerCompPtr->RemoveSession(sessionId)){
			isComplete = false;
			SendErrorMessage(0, QStringLiteral("The session '%1' ended at the provider could not be removed").arg(QString::fromUtf8(sessionId)));
		}
	}

	if (!isComplete){
		return CreateResponse(false, QStringLiteral("Not every session could be ended"), request);
	}

	return CreateResponse(true, QString(), request);
}


// private methods

imtrest::ConstResponsePtr CExternalBackchannelLogoutServletComp::CreateResponse(
			bool isAccepted,
			const QString& errorDescription,
			const imtrest::CHttpRequest& request) const
{
	QByteArray body;
	if (!isAccepted){
		// RFC 6749, 5.2 error format, as Back-Channel Logout 1.0, 2.8 suggests
		QJsonObject error;
		error.insert(QStringLiteral("error"), QStringLiteral("invalid_request"));
		error.insert(QStringLiteral("error_description"), errorDescription);
		body = QJsonDocument(error).toJson(QJsonDocument::Compact);
	}

	imtrest::ConstResponsePtr responsePtr(request.GetProtocolEngine().CreateResponse(
				request,
				isAccepted ? imtrest::IProtocolEngine::SC_OK : imtrest::IProtocolEngine::SC_BAD_REQUEST,
				body,
				QByteArrayLiteral("application/json")).PopInterfacePtr());

	imtrest::CHttpResponse* httpResponsePtr = dynamic_cast<imtrest::CHttpResponse*>(const_cast<imtrest::IResponse*>(responsePtr.GetPtr()));
	if (httpResponsePtr != nullptr){
		imtrest::IResponse::Headers headers = httpResponsePtr->GetHeaders();
		headers.insert(QByteArrayLiteral("Cache-Control"), QByteArrayLiteral("no-store"));
		httpResponsePtr->SetHeaders(headers);
	}

	return responsePtr;
}


} // namespace imtauthgql


