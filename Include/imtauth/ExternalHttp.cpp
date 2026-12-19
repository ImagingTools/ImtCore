// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/ExternalHttp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QEventLoop>
#include <QtCore/QJsonDocument>
#include <QtCore/QUrl>
#include <QtCore/QUuid>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

// ImtCore includes
#include <imtauth/IExternalOidcProvider.h>
#include <imtcrypt/CJsonWebSignature.h>


namespace imtauth
{


namespace ExternalHttp
{


// Microsoft Entra ID accepts assertions valid for 5 to 10 minutes
constexpr qint64 s_assertionLifetimeSecs	= 300;


bool SendRequest(const Request& request, QJsonObject& response, QString& errorMessage, int* statusCodePtr)
{
	if (statusCodePtr != nullptr){
		*statusCodePtr = 0;
	}

	QNetworkRequest networkRequest{QUrl(request.url)};
	networkRequest.setTransferTimeout(request.timeout);
	networkRequest.setRawHeader(QByteArrayLiteral("Accept"), QByteArrayLiteral("application/json"));
	if (!request.bearerToken.isEmpty()){
		networkRequest.setRawHeader(QByteArrayLiteral("Authorization"), QByteArrayLiteral("Bearer ") + request.bearerToken);
	}

	// Owns the reply, both live only for this request in the calling thread.
	QNetworkAccessManager networkManager;

	QNetworkReply* replyPtr = nullptr;
	if (request.body.isEmpty()){
		replyPtr = networkManager.get(networkRequest);
	}
	else{
		const QByteArray contentType = request.contentType.isEmpty() ? QByteArrayLiteral("application/x-www-form-urlencoded") : request.contentType;
		networkRequest.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
		replyPtr = networkManager.post(networkRequest, request.body);
	}

	if (!replyPtr->isFinished()){
		QEventLoop eventLoop;
		QObject::connect(replyPtr, &QNetworkReply::finished, &eventLoop, &QEventLoop::quit);
		eventLoop.exec(QEventLoop::ExcludeUserInputEvents);
	}

	if (statusCodePtr != nullptr){
		*statusCodePtr = replyPtr->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	}

	const QByteArray body = replyPtr->readAll();
	const QJsonDocument document = QJsonDocument::fromJson(body);
	response = document.object();

	const QString host = QUrl(request.url).host();

	if (replyPtr->error() != QNetworkReply::NoError){
		// OAuth 2.0 errors (RFC 6749, 5.2) and Microsoft Graph errors ({"error": {"code", "message"}})
		QString providerError = response.value(QStringLiteral("error_description")).toString();
		if (providerError.isEmpty()){
			const QJsonObject error = response.value(QStringLiteral("error")).toObject();
			providerError = error.value(QStringLiteral("message")).toString();
		}

		errorMessage = QStringLiteral("Request to '%1' failed: %2").arg(host, providerError.isEmpty() ? replyPtr->errorString() : providerError);

		return false;
	}

	if (!document.isObject()){
		errorMessage = QStringLiteral("Request to '%1' returned no JSON object").arg(host);

		return false;
	}

	return true;
}


QByteArray CreateFormBody(const QUrlQuery& query)
{
	QByteArray retVal = query.toString(QUrl::FullyEncoded).toUtf8();
	retVal.replace('+', "%2B");

	return retVal;
}


bool AddClientAuthentication(const IExternalOidcProvider& provider, const QString& tokenEndpoint, QUrlQuery& query, QString& errorMessage)
{
	const QByteArray clientId = provider.GetClientId();
	query.addQueryItem(QStringLiteral("client_id"), QString::fromUtf8(clientId));

	const QByteArray certificate = provider.GetClientCertificate();
	const QByteArray privateKey = provider.GetClientPrivateKey();
	if (!certificate.isEmpty() || !privateKey.isEmpty()){
		// A certificate replaces the secret: an assertion that cannot be made is an error, not a reason to fall back
		const QByteArray assertion = CreateClientAssertion(clientId, tokenEndpoint, certificate, privateKey, QDateTime::currentSecsSinceEpoch(), &errorMessage);
		if (assertion.isEmpty()){
			errorMessage = QStringLiteral("The client assertion cannot be created: %1").arg(errorMessage);

			return false;
		}

		query.addQueryItem(QStringLiteral("client_assertion_type"), QStringLiteral("urn:ietf:params:oauth:client-assertion-type:jwt-bearer"));
		query.addQueryItem(QStringLiteral("client_assertion"), QString::fromLatin1(assertion));

		return true;
	}

	const QByteArray clientSecret = provider.GetClientSecret();
	if (!clientSecret.isEmpty()){
		query.addQueryItem(QStringLiteral("client_secret"), QString::fromUtf8(clientSecret));
	}

	return true;
}


QByteArray CreateClientAssertion(
			const QByteArray& clientId,
			const QString& tokenEndpoint,
			const QByteArray& certificatePem,
			const QByteArray& privateKeyPem,
			qint64 issuedAt,
			QString* errorPtr)
{
	const QByteArray thumbprint = GetCertificateThumbprint(certificatePem);
	if (clientId.isEmpty() || tokenEndpoint.isEmpty() || thumbprint.isEmpty() || privateKeyPem.isEmpty()){
		if (errorPtr != nullptr){
			*errorPtr = QStringLiteral("Client ID, token endpoint, certificate and private key are needed");
		}

		return QByteArray();
	}

	QJsonObject header;
	header.insert(QStringLiteral("alg"), QStringLiteral("PS256"));
	header.insert(QStringLiteral("typ"), QStringLiteral("JWT"));
	header.insert(QStringLiteral("x5t#S256"), QString::fromLatin1(thumbprint));

	QJsonObject payload;
	payload.insert(QStringLiteral("aud"), tokenEndpoint);
	payload.insert(QStringLiteral("iss"), QString::fromUtf8(clientId));
	payload.insert(QStringLiteral("sub"), QString::fromUtf8(clientId));
	payload.insert(QStringLiteral("jti"), QUuid::createUuid().toString(QUuid::WithoutBraces));
	payload.insert(QStringLiteral("nbf"), issuedAt);
	payload.insert(QStringLiteral("iat"), issuedAt);
	payload.insert(QStringLiteral("exp"), issuedAt + s_assertionLifetimeSecs);

	return imtcrypt::CJsonWebSignature::Sign(header, payload, privateKeyPem, errorPtr);
}


QByteArray GetCertificateThumbprint(const QByteArray& certificatePem)
{
	static const QByteArray s_beginMarker = QByteArrayLiteral("-----BEGIN CERTIFICATE-----");
	static const QByteArray s_endMarker = QByteArrayLiteral("-----END CERTIFICATE-----");

	const qsizetype begin = certificatePem.indexOf(s_beginMarker);
	if (begin < 0){
		return QByteArray();
	}

	const qsizetype contentBegin = begin + s_beginMarker.size();
	const qsizetype end = certificatePem.indexOf(s_endMarker, contentBegin);
	if (end < 0){
		return QByteArray();
	}

	QByteArray base64 = certificatePem.mid(contentBegin, end - contentBegin);
	base64 = base64.simplified().replace(' ', QByteArray());

	const QByteArray::FromBase64Result decoded = QByteArray::fromBase64Encoding(base64, QByteArray::AbortOnBase64DecodingErrors);
	if (!decoded || decoded.decoded.isEmpty()){
		return QByteArray();
	}

	return imtcrypt::CJsonWebSignature::EncodeBase64Url(QCryptographicHash::hash(decoded.decoded, QCryptographicHash::Sha256));
}


QByteArray GetBrowserKeyCookieName()
{
	return QByteArrayLiteral("__Host-ImtExternalLogin");
}


QByteArray HashBrowserKey(const QByteArray& browserKey)
{
	return QCryptographicHash::hash(browserKey, QCryptographicHash::Sha256).toHex();
}


bool IsBrowserKeyOf(const QByteArray& browserKey, const QByteArray& browserKeyHash)
{
	if (browserKey.isEmpty() || browserKeyHash.isEmpty()){
		return false;
	}

	const QByteArray hash = HashBrowserKey(browserKey);
	if (hash.size() != browserKeyHash.size()){
		return false;
	}

	// Compared in constant time: the hash is a secret of the server
	char difference = 0;
	for (qsizetype i = 0; i < hash.size(); ++i){
		difference |= hash.at(i) ^ browserKeyHash.at(i);
	}

	return difference == 0;
}


QByteArray ReadCookie(const QByteArray& cookieHeader, const QByteArray& name)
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


} // namespace ExternalHttp


} // namespace imtauth


