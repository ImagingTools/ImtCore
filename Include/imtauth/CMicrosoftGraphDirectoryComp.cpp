// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CMicrosoftGraphDirectoryComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QMutexLocker>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>

// ImtCore includes
#include <imtauth/CMicrosoftOidcProviderComp.h>
#include <imtauth/ExternalHttp.h>
#include <imtauth/IExternalOidcProvider.h>


namespace imtauth
{


// A token is renewed before it expires, so a request does not start with a token that runs out on the way
constexpr qint64	s_tokenRenewalMarginSecs	= 300;
constexpr qint64	s_minTokenLifetimeSecs		= 60;
constexpr int		s_httpOk					= 200;
constexpr int		s_httpUnauthorized			= 401;
constexpr int		s_httpNotFound				= 404;


// public methods

// reimplemented (imtauth::IExternalDirectory)

bool CMicrosoftGraphDirectoryComp::IsDirectoryOf(const IExternalOidcProvider& provider) const
{
	if (m_providerIdsAttrPtr.GetCount() > 0){
		const QByteArray providerId = provider.GetProviderId();
		for (int i = 0; i < m_providerIdsAttrPtr.GetCount(); ++i){
			if (m_providerIdsAttrPtr[i] == providerId){
				return true;
			}
		}

		return false;
	}

	return provider.GetProviderType() == QByteArrayLiteral("Microsoft");
}


bool CMicrosoftGraphDirectoryComp::ReadGroups(const IExternalOidcProvider& provider, const QString& subject, QStringList& groups, QString& errorMessage) const
{
	groups.clear();

	Account account;
	if (!ParseSubject(provider, subject, account, errorMessage)){
		return false;
	}

	QJsonObject body;
	body.insert(QStringLiteral("securityEnabledOnly"), *m_securityGroupsOnlyAttrPtr);

	QJsonObject response;
	int statusCode = 0;
	if (!SendGraphRequest(
				provider,
				account.tenantId,
				QStringLiteral("/v1.0/users/%1/getMemberGroups").arg(account.objectId),
				QJsonDocument(body).toJson(QJsonDocument::Compact),
				response,
				statusCode,
				errorMessage)){
		return false;
	}

	const QJsonValue value = response.value(QStringLiteral("value"));
	if (!value.isArray()){
		errorMessage = QStringLiteral("Microsoft Graph returned no groups");

		return false;
	}

	for (const QJsonValue& groupId : value.toArray()){
		const QString group = groupId.toString().trimmed();
		if (!group.isEmpty()){
			groups.append(group);
		}
	}

	return true;
}


IExternalDirectory::AccountState CMicrosoftGraphDirectoryComp::ReadAccountState(const IExternalOidcProvider& provider, const QString& subject, QString& errorMessage) const
{
	Account account;
	if (!ParseSubject(provider, subject, account, errorMessage)){
		return AS_UNKNOWN;
	}

	QJsonObject response;
	int statusCode = 0;
	const bool isSent = SendGraphRequest(
				provider,
				account.tenantId,
				QStringLiteral("/v1.0/users/%1?$select=id,accountEnabled").arg(account.objectId),
				QByteArray(),
				response,
				statusCode,
				errorMessage);

	if (!isSent){
		// Only the explicit answer that the user does not exist counts; a missing permission is 403, an outage no answer
		const QString errorCode = response.value(QStringLiteral("error")).toObject().value(QStringLiteral("code")).toString();
		if (statusCode == s_httpNotFound && errorCode == QStringLiteral("Request_ResourceNotFound")){
			return AS_DELETED;
		}

		return AS_UNKNOWN;
	}

	if (response.value(QStringLiteral("id")).toString().compare(account.objectId, Qt::CaseInsensitive) != 0){
		errorMessage = QStringLiteral("Microsoft Graph returned another account");

		return AS_UNKNOWN;
	}

	const QJsonValue isEnabled = response.value(QStringLiteral("accountEnabled"));
	if (!isEnabled.isBool()){
		errorMessage = QStringLiteral("Microsoft Graph returned no account state, is User.Read.All granted?");

		return AS_UNKNOWN;
	}

	return isEnabled.toBool() ? AS_ENABLED : AS_DISABLED;
}


// private methods

bool CMicrosoftGraphDirectoryComp::ParseSubject(const IExternalOidcProvider& provider, const QString& subject, Account& account, QString& errorMessage) const
{
	// "tid/oid": both are GUIDs, so nothing of the identifier can change the path of a Microsoft Graph request
	const QStringList parts = subject.split(QLatin1Char('/'));
	if (parts.count() != 2 || !CMicrosoftOidcProviderComp::IsTenantId(parts[0]) || !CMicrosoftOidcProviderComp::IsTenantId(parts[1])){
		errorMessage = QStringLiteral("The account identifier is not a tenant and an object ID");

		return false;
	}

	account.tenantId = parts[0].toLower();
	account.objectId = parts[1].toLower();

	const QStringList tenantIds = provider.GetTenantIds();
	if (!tenantIds.isEmpty() && !tenantIds.contains(account.tenantId, Qt::CaseInsensitive)){
		errorMessage = QStringLiteral("The tenant of the account is not allowed for the provider");

		return false;
	}

	return true;
}


QString CMicrosoftGraphDirectoryComp::GetGraphEndpoint() const
{
	QString endpoint = (*m_graphEndpointAttrPtr).trimmed();
	while (endpoint.endsWith(QLatin1Char('/'))){
		endpoint.chop(1);
	}

	return endpoint;
}


bool CMicrosoftGraphDirectoryComp::SendGraphRequest(
			const IExternalOidcProvider& provider,
			const QString& tenantId,
			const QString& path,
			const QByteArray& jsonBody,
			QJsonObject& response,
			int& statusCode,
			QString& errorMessage) const
{
	for (int attempt = 0; attempt < 2; ++attempt){
		QByteArray accessToken;
		if (!GetApplicationToken(provider, tenantId, attempt > 0, accessToken, errorMessage)){
			statusCode = 0;

			return false;
		}

		ExternalHttp::Request request;
		request.url = GetGraphEndpoint() + path;
		request.body = jsonBody;
		request.contentType = QByteArrayLiteral("application/json");
		request.bearerToken = accessToken;
		request.timeout = *m_requestTimeoutAttrPtr;

		if (ExternalHttp::SendRequest(request, response, errorMessage, &statusCode) && statusCode == s_httpOk){
			return true;
		}

		if (statusCode != s_httpUnauthorized){
			return false;
		}
	}

	return false;
}


bool CMicrosoftGraphDirectoryComp::GetApplicationToken(
			const IExternalOidcProvider& provider,
			const QString& tenantId,
			bool isRenewalForced,
			QByteArray& accessToken,
			QString& errorMessage) const
{
	const QByteArray cacheKey = GetTokenCacheKey(provider, tenantId);
	const QDateTime now = QDateTime::currentDateTimeUtc();

	if (!isRenewalForced){
		QMutexLocker locker(&m_tokenMutex);

		const CachedToken cachedToken = m_tokens.value(cacheKey);
		if (!cachedToken.accessToken.isEmpty() && cachedToken.expiresAt > now){
			accessToken = cachedToken.accessToken;

			return true;
		}
	}

	const QString tokenEndpoint = GetTenantTokenEndpoint(provider, tenantId);
	if (tokenEndpoint.isEmpty()){
		errorMessage = QStringLiteral("The token endpoint of the tenant is unknown");

		return false;
	}

	QUrlQuery query;
	query.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("client_credentials"));
	query.addQueryItem(QStringLiteral("scope"), GetGraphEndpoint() + QStringLiteral("/.default"));
	if (!ExternalHttp::AddClientAuthentication(provider, tokenEndpoint, query, errorMessage)){
		return false;
	}

	ExternalHttp::Request request;
	request.url = tokenEndpoint;
	request.body = ExternalHttp::CreateFormBody(query);
	request.timeout = *m_requestTimeoutAttrPtr;

	QJsonObject response;
	if (!ExternalHttp::SendRequest(request, response, errorMessage)){
		return false;
	}

	accessToken = response.value(QStringLiteral("access_token")).toString().toLatin1();
	if (accessToken.isEmpty()){
		errorMessage = QStringLiteral("The token response contains no access token");

		return false;
	}

	const qint64 lifetime = response.value(QStringLiteral("expires_in")).toVariant().toLongLong();

	CachedToken cachedToken;
	cachedToken.accessToken = accessToken;
	cachedToken.expiresAt = now.addSecs(qMax(s_minTokenLifetimeSecs, lifetime - s_tokenRenewalMarginSecs));

	QMutexLocker locker(&m_tokenMutex);
	m_tokens.insert(cacheKey, cachedToken);

	return true;
}


QByteArray CMicrosoftGraphDirectoryComp::GetTokenCacheKey(const IExternalOidcProvider& provider, const QString& tenantId)
{
	// The credentials are part of the key: a new secret or certificate in the settings gets a new token
	QCryptographicHash hash(QCryptographicHash::Sha256);
	hash.addData(provider.GetProviderId());
	hash.addData(QByteArrayView("\n"));
	hash.addData(tenantId.toUtf8());
	hash.addData(QByteArrayView("\n"));
	hash.addData(provider.GetClientId());
	hash.addData(QByteArrayView("\n"));
	hash.addData(provider.GetClientSecret());
	hash.addData(QByteArrayView("\n"));
	hash.addData(provider.GetClientCertificate());

	return hash.result();
}


QString CMicrosoftGraphDirectoryComp::GetTenantTokenEndpoint(const IExternalOidcProvider& provider, const QString& tenantId)
{
	static const QString s_tokenPath = QStringLiteral("/oauth2/v2.0/token");

	const QString tokenEndpoint = provider.GetTokenEndpoint();
	if (!tokenEndpoint.endsWith(s_tokenPath)){
		return QString();
	}

	const QString tenantBase = tokenEndpoint.left(tokenEndpoint.size() - s_tokenPath.size());
	const int separator = tenantBase.lastIndexOf(QLatin1Char('/'));
	if (separator < 0){
		return QString();
	}

	return tenantBase.left(separator + 1) + tenantId + s_tokenPath;
}


} // namespace imtauth


