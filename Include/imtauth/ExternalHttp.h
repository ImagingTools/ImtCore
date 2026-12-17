// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QString>
#include <QtCore/QUrlQuery>


namespace imtauth
{


class IExternalOidcProvider;


/**
	Requests of the server to external identity providers and directories: synchronous, in the calling thread,
	answered with a JSON object.
*/
namespace ExternalHttp
{


struct Request
{
	QString url;

	/**
		Body of a POST request; empty sends a GET request.
	*/
	QByteArray body;

	/**
		Content type of the body, \c application/x-www-form-urlencoded if empty.
	*/
	QByteArray contentType;

	QByteArray bearerToken;

	/**
		Transfer timeout in milliseconds.
	*/
	int timeout = 15000;
};


/**
	Send the request and read the JSON object of the answer.
	\param response		[out] JSON object of the answer, also of an error answer.
	\param statusCodePtr	[out, optional] HTTP status code, 0 if no answer arrived.
	\return true if the request succeeded and the answer is a JSON object.
*/
bool SendRequest(const Request& request, QJsonObject& response, QString& errorMessage, int* statusCodePtr = nullptr);


/**
	Body of a form request; '+' is encoded, a form would read it as a space.
*/
QByteArray CreateFormBody(const QUrlQuery& query);


/**
	Add the client authentication of a token request (OAuth 2.0, RFC 6749 2.3): client ID and a signed client assertion
	(private_key_jwt, RFC 7523) if the provider has a client certificate, otherwise the client secret, if any.
	\param tokenEndpoint	the endpoint the request goes to, audience of the assertion.
	\return false if the assertion cannot be created.
*/
bool AddClientAuthentication(const IExternalOidcProvider& provider, const QString& tokenEndpoint, QUrlQuery& query, QString& errorMessage);


/**
	Signed client assertion (RFC 7523, as Microsoft Entra ID requires it): header \c alg PS256, \c typ JWT and
	\c x5t#S256 (SHA-256 thumbprint of the certificate); claims \c aud (token endpoint), \c iss and \c sub
	(client ID), \c jti, \c nbf, \c iat and \c exp (5 minutes later).
	\return empty if the certificate or the key cannot be used.
*/
QByteArray CreateClientAssertion(
			const QByteArray& clientId,
			const QString& tokenEndpoint,
			const QByteArray& certificatePem,
			const QByteArray& privateKeyPem,
			qint64 issuedAt,
			QString* errorPtr = nullptr);


/**
	SHA-256 thumbprint of the first certificate of a PEM text, base64url encoded; empty if there is none.
*/
QByteArray GetCertificateThumbprint(const QByteArray& certificatePem);

/**
	Name of the cookie keeping the browser key of an external sign-in (\sa IExternalLoginCallbackHandler::HandleCallback).
	It binds a finished sign-in to the browser that went through the provider.
*/
QByteArray GetBrowserKeyCookieName();

/**
	Hash of a browser key, as IExternalLoginController::LoginResult::browserKeyHash keeps it.
*/
QByteArray HashBrowserKey(const QByteArray& browserKey);

/**
	Check whether a browser key belongs to a login: false for an empty key or hash.
*/
bool IsBrowserKeyOf(const QByteArray& browserKey, const QByteArray& browserKeyHash);

/**
	Value of a cookie in a Cookie header; empty if it is not set.
*/
QByteArray ReadCookie(const QByteArray& cookieHeader, const QByteArray& name);


} // namespace ExternalHttp


} // namespace imtauth


