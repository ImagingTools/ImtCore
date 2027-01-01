// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CExternalLoginControllerComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QEventLoop>
#include <QtCore/QJsonDocument>
#include <QtCore/QMutexLocker>
#include <QtCore/QRandomGenerator>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtCore/QUuid>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

// ACF includes
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/IIdentifiable.h>
#include <imtauth/CollectionSelection.h>
#include <imtauth/UserIdentifiers.h>
#include <imtbase/CComplexCollectionFilter.h>
#include <imtauth/IRole.h>
#include <imtauth/ExternalHttp.h>
#include <imtauth/UserSessions.h>
#include <imtcrypt/CJsonWebSignature.h>


namespace imtauth
{


namespace
{


constexpr int		s_maxPendingLogins			= 10000;
constexpr qint64	s_clockSkewSecs				= 120;
constexpr int		s_maxSecondFactorAttempts	= 5;
constexpr qint64	s_secondFactorTimeoutSecs	= 300;
constexpr qint64	s_minKeyRefreshIntervalSecs	= 60;
// A discovery document that cannot be read is not asked for again within this time: every sign-in step would wait for it
constexpr qint64	s_discoveryRetrySecs		= 60;
constexpr qint64	s_cleanupIntervalSecs		= 60;
constexpr qint64	s_logoutTokenMaxAgeSecs		= 600;
constexpr qint64	s_maxSessionRecordDays		= 30;
constexpr qint64	s_syncMarkDays				= 3650;

// A directory that reports more than this many accounts and more than half of them as gone is taken as misconfigured
constexpr int		s_syncGuardMinCount			= 5;

const QByteArray s_loginKind = QByteArrayLiteral("Login");
const QByteArray s_sessionKind = QByteArrayLiteral("Session");
const QByteArray s_providerSessionKind = QByteArrayLiteral("ProviderSession");
const QByteArray s_logoutTokenKind = QByteArrayLiteral("LogoutToken");
const QByteArray s_browserSessionKind = QByteArrayLiteral("BrowserSession");
const QByteArray s_syncDisabledKind = QByteArrayLiteral("SyncDisabled");
const QByteArray s_providerSessionPrefix = QByteArrayLiteral("sid:");
const QByteArray s_browserSessionPrefix = QByteArrayLiteral("browser:");
const QByteArray s_syncDisabledPrefix = QByteArrayLiteral("syncdisabled:");
const QString s_tenantPlaceholder = QStringLiteral("{tenantid}");
const QString s_backchannelLogoutEvent = QStringLiteral("http://schemas.openid.net/event/backchannel-logout");


QString ToText(const QByteArray& data)
{
	return QString::fromUtf8(data);
}


QByteArray ToHash(const QByteArray& data)
{
	return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}


bool IsAudienceValid(const QJsonObject& claims, const QString& clientId)
{
	const QJsonValue audience = claims.value(QStringLiteral("aud"));
	if (audience.isArray()){
		const QJsonArray audiences = audience.toArray();
		if (!audiences.contains(clientId)){
			return false;
		}

		// OpenID Connect Core 3.1.3.7, 4. and 5.: with several audiences the token names the client it was issued to
		if (audiences.count() > 1 && claims.value(QStringLiteral("azp")).toString() != clientId){
			return false;
		}

		return true;
	}

	return audience.toString() == clientId;
}


} // namespace


// public methods

// reimplemented (imtauth::IExternalLoginController)

IExternalLoginController::Providers CExternalLoginControllerComp::GetProviders() const
{
	Providers retVal;

	const ProviderEntries entries = CollectProviders();
	for (const ProviderEntry& entry : entries){
		retVal.append(CreateProviderInfo(*entry.providerPtr));
	}

	return retVal;
}


bool CExternalLoginControllerComp::BeginLogin(
			const QByteArray& providerId,
			const QByteArray& productId,
			const QByteArray& linkUserId,
			const QByteArray& /*languageId*/,
			QByteArray& loginId,
			QString& authorizationUrl,
			QString& errorMessage) const
{
	ProviderEntry entry;
	if (!FindProvider(providerId, entry)){
		errorMessage = QStringLiteral("Unknown sign-in provider '%1'").arg(ToText(providerId));

		return false;
	}

	const IExternalOidcProvider& provider = *entry.providerPtr;

	const QString callbackUrl = GetCallbackUrl();
	if (callbackUrl.isEmpty()){
		errorMessage = QStringLiteral("Sign-in with external accounts is not configured");
		SendErrorMessage(0, QStringLiteral("The callback URL is not set, the external sign-in cannot start"));

		return false;
	}

	Endpoints endpoints;
	QString endpointError;
	if (!ResolveEndpoints(provider, endpoints, endpointError)){
		errorMessage = QStringLiteral("%1 cannot be reached at the moment. Please try again later.").arg(provider.GetProviderName());
		SendErrorMessage(0, QStringLiteral("The sign-in with '%1' cannot start: %2").arg(ToText(providerId), endpointError));

		return false;
	}

	PendingLogin login;
	login.providerId = providerId;
	login.callbackUrl = callbackUrl;
	login.state = CreateRandomString();
	login.nonce = CreateRandomString();
	login.productId = productId;
	login.linkUserId = linkUserId;
	login.expiresAt = QDateTime::currentDateTimeUtc().addSecs(*m_loginTimeoutAttrPtr);
	login.result.status = LS_PENDING;
	login.result.productId = productId;
	login.result.providerId = providerId;

	QUrlQuery query;
	query.addQueryItem(QStringLiteral("response_type"), QStringLiteral("code"));
	query.addQueryItem(QStringLiteral("client_id"), ToText(provider.GetClientId()));
	query.addQueryItem(QStringLiteral("redirect_uri"), callbackUrl);
	query.addQueryItem(QStringLiteral("scope"), provider.GetScopes());
	query.addQueryItem(QStringLiteral("state"), QString::fromLatin1(login.state));

	if (provider.IsOpenIdConnect()){
		query.addQueryItem(QStringLiteral("nonce"), QString::fromLatin1(login.nonce));
	}

	if (provider.IsPkceSupported()){
		login.codeVerifier = CreateRandomString();

		const QByteArray codeChallenge = QCryptographicHash::hash(login.codeVerifier, QCryptographicHash::Sha256)
					.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);

		query.addQueryItem(QStringLiteral("code_challenge"), QString::fromLatin1(codeChallenge));
		query.addQueryItem(QStringLiteral("code_challenge_method"), QStringLiteral("S256"));
	}

	const IExternalOidcProvider::QueryItems additionalParams = provider.GetAuthorizationParams();
	for (const QPair<QString, QString>& param : additionalParams){
		query.addQueryItem(param.first, param.second);
	}

	QUrl url(endpoints.authorization);
	url.setQuery(query);

	RemoveExpiredRecords();

	const int pendingCount = m_recordStore.GetCount(s_loginKind);
	if (pendingCount < 0 || pendingCount >= s_maxPendingLogins){
		errorMessage = QStringLiteral("Too many sign-in requests. Please try again later.");
		SendWarningMessage(0, pendingCount < 0 ? QStringLiteral("The pending sign-ins cannot be counted") : errorMessage);

		return false;
	}

	loginId = CreateRandomString();
	if (!StoreLogin(loginId, login, true)){
		loginId.clear();
		errorMessage = QStringLiteral("The sign-in cannot start at the moment. Please try again later.");
		SendErrorMessage(0, QStringLiteral("The pending sign-in with '%1' cannot be stored").arg(ToText(providerId)));

		return false;
	}

	authorizationUrl = url.toString(QUrl::FullyEncoded);

	return true;
}


IExternalLoginController::LoginResult CExternalLoginControllerComp::TakeLoginResult(const QByteArray& loginId) const
{
	RemoveExpiredRecords();

	PendingLogin login;
	if (!ReadLogin(loginId, login)){
		return LoginResult();
	}

	if (login.result.status == LS_PENDING){
		return login.result;
	}

	// A finished result is handed out once: only the caller that removes the record gets it
	CExternalLoginRecord record;
	if (!m_recordStore.Take(GetLoginRecordId(loginId), record) || !DeserializeLogin(record.GetData(), login)){
		return LoginResult();
	}

	return login.result;
}


IExternalLoginController::LinkedAccounts CExternalLoginControllerComp::GetLinkedAccounts(const QByteArray& userId) const
{
	LinkedAccounts retVal;

	const IExternalIdentityManager::Identities identities = m_identityManagerCompPtr->GetUserIdentities(userId);
	for (const IExternalIdentitySharedPtr& identityPtr : identities){
		LinkedAccount account;
		account.providerId = identityPtr->GetProviderId();
		account.email = identityPtr->GetEmail();
		account.linkedAt = identityPtr->GetLinkedAt();
		account.lastSignInAt = identityPtr->GetLastSignInAt();

		retVal.append(account);
	}

	return retVal;
}


bool CExternalLoginControllerComp::UnlinkAccount(const QByteArray& userId, const QByteArray& providerId, QString& errorMessage) const
{
	const IExternalIdentityManager::Identities identities = m_identityManagerCompPtr->GetUserIdentities(userId);

	IExternalIdentitySharedPtr unlinkedIdentityPtr;
	for (const IExternalIdentitySharedPtr& identityPtr : identities){
		if (identityPtr->GetProviderId() == providerId){
			unlinkedIdentityPtr = identityPtr;
		}
	}

	if (!unlinkedIdentityPtr.IsValid()){
		errorMessage = QStringLiteral("The account is not linked.");

		return false;
	}

	IUserInfoSharedPtr userPtr = GetUser(userId);
	const bool hasPassword = userPtr.IsValid() && !userPtr->GetSystemInfos().isEmpty();
	if (!hasPassword && identities.count() < 2){
		errorMessage = QStringLiteral("This account is the only way to sign in, it cannot be unlinked.");

		return false;
	}

	// The provider required for the e-mail of the user stays linked: without it the user could not sign in
	if (userPtr.IsValid()){
		const ProviderInfo requiredProvider = GetRequiredProviderForEmail(userPtr->GetMail());
		if (requiredProvider.id == providerId){
			errorMessage = QStringLiteral("Your organization signs in with %1 only, the account cannot be unlinked.").arg(requiredProvider.name);

			return false;
		}
	}

	if (!m_identityManagerCompPtr->RemoveIdentity(unlinkedIdentityPtr->GetId())){
		errorMessage = QStringLiteral("The account could not be unlinked.");

		return false;
	}

	SendInfoMessage(0, QStringLiteral("The '%1' account was unlinked from the user '%2'").arg(ToText(providerId), ToText(userId)));

	return true;
}


IExternalLoginController::ProviderInfo CExternalLoginControllerComp::FindProviderForEmail(const QString& email) const
{
	const QString domain = GetEmailDomain(email);
	if (domain.isEmpty()){
		return ProviderInfo();
	}

	const ProviderEntries entries = CollectProviders();
	for (const ProviderEntry& entry : entries){
		if (entry.providerPtr->GetEmailDomains().contains(domain)){
			return CreateProviderInfo(*entry.providerPtr);
		}
	}

	return ProviderInfo();
}


IExternalLoginController::ProviderInfo CExternalLoginControllerComp::GetRequiredProviderForEmail(const QString& email) const
{
	const QString domain = GetEmailDomain(email);
	if (domain.isEmpty()){
		return ProviderInfo();
	}

	// Also a provider that cannot be offered at the moment keeps the password closed: its setting is the decision
	for (int i = 0; i < m_providersCompPtr.GetCount(); ++i){
		const IExternalOidcProvider* providerPtr = m_providersCompPtr[i];
		if (providerPtr != nullptr && providerPtr->IsPasswordSignInDisabled() && providerPtr->GetEmailDomains().contains(domain)){
			return CreateProviderInfo(*providerPtr);
		}
	}

	if (m_providerListCompPtr.IsValid()){
		const IExternalOidcProviderList::Providers providers = m_providerListCompPtr->GetProviders();
		for (const IExternalOidcProviderSharedPtr& providerPtr : providers){
			if (providerPtr.IsValid() && providerPtr->IsPasswordSignInDisabled() && providerPtr->GetEmailDomains().contains(domain)){
				return CreateProviderInfo(*providerPtr);
			}
		}
	}

	return ProviderInfo();
}


bool CExternalLoginControllerComp::IsEmailDomainOfProvider(const ProviderEntry& entry, const QString& email) const
{
	const QString domain = GetEmailDomain(email);
	if (domain.isEmpty()){
		return false;
	}

	// A provider with e-mail domains vouches for these domains only
	const QStringList domains = entry.providerPtr->GetEmailDomains();
	if (!domains.isEmpty()){
		return domains.contains(domain);
	}

	// A provider of the run-time list is run by an organization, which can put any e-mail into its tokens:
	// without domains it vouches for none
	return !entry.ownerPtr.IsValid();
}


bool CExternalLoginControllerComp::IsSuperuser(const QByteArray& userId, const IUserInfo& user) const
{
	const QByteArray superuserId = *m_superuserIdAttrPtr;

	return user.IsAdmin() || (!superuserId.isEmpty() && (userId == superuserId || user.GetId() == superuserId));
}


QString CExternalLoginControllerComp::GetRequiredProviderRefusal(const IExternalOidcProvider& provider, const QString& email) const
{
	const ProviderInfo requiredProvider = GetRequiredProviderForEmail(email);
	if (requiredProvider.id.isEmpty() || requiredProvider.id == provider.GetProviderId()){
		return QString();
	}

	SendWarningMessage(0, QStringLiteral("The sign-in with '%1' was refused: the organization of '%2' signs in with '%3' only")
				.arg(ToText(provider.GetProviderId()), email, ToText(requiredProvider.id)));

	return QStringLiteral("Your organization signs in with %1 only.").arg(requiredProvider.name);
}


bool CExternalLoginControllerComp::ReturnLoginResult(const QByteArray& loginId, const LoginResult& result) const
{
	if (loginId.isEmpty() || result.status != LS_SIGNED_IN || result.secondFactorAttempts >= s_maxSecondFactorAttempts){
		return false;
	}

	PendingLogin login;
	login.providerId = result.providerId;
	login.productId = result.productId;
	login.result = result;
	login.expiresAt = QDateTime::currentDateTimeUtc().addSecs(qMin<qint64>(*m_loginTimeoutAttrPtr, s_secondFactorTimeoutSecs));

	return StoreLogin(loginId, login, true);
}


bool CExternalLoginControllerComp::RegisterSession(const QByteArray& sessionId, const LoginResult& result, const QDateTime& expiresAt) const
{
	if (sessionId.isEmpty() || result.providerId.isEmpty() || result.subject.isEmpty()){
		return false;
	}

	QJsonObject data;
	data.insert(QStringLiteral("providerId"), ToText(result.providerId));
	data.insert(QStringLiteral("userId"), ToText(result.userId));
	data.insert(QStringLiteral("subject"), result.subject);
	data.insert(QStringLiteral("providerSessionId"), result.providerSessionId);
	data.insert(QStringLiteral("idToken"), result.idToken);

	const QDateTime recordExpiresAt = expiresAt.isValid() ? expiresAt : QDateTime::currentDateTimeUtc().addDays(s_maxSessionRecordDays);

	CExternalLoginRecord record;
	record.SetId(sessionId);
	record.SetKind(s_sessionKind);
	record.SetLookupKey(GetSessionLookupKey(result.providerId, result.subject));
	record.SetExpiresAt(recordExpiresAt);
	record.SetData(QJsonDocument(data).toJson(QJsonDocument::Compact));
	if (!m_recordStore.Insert(record)){
		SendWarningMessage(0, QStringLiteral("The session '%1' of the '%2' account is not remembered, a sign-out at the provider will not end it")
					.arg(ToText(sessionId), ToText(result.providerId)));

		return false;
	}

	if (!result.providerSessionId.isEmpty()){
		CExternalLoginRecord providerSessionRecord;
		providerSessionRecord.SetId(s_providerSessionPrefix + sessionId);
		providerSessionRecord.SetKind(s_providerSessionKind);
		providerSessionRecord.SetLookupKey(GetProviderSessionLookupKey(result.providerId, result.providerSessionId));
		providerSessionRecord.SetExpiresAt(recordExpiresAt);
		providerSessionRecord.SetData(sessionId);
		if (!m_recordStore.Insert(providerSessionRecord)){
			SendWarningMessage(0, QStringLiteral("The provider session of the session '%1' is not remembered").arg(ToText(sessionId)));
		}
	}

	if (!result.browserKeyHash.isEmpty()){
		CExternalLoginRecord browserRecord;
		browserRecord.SetId(s_browserSessionPrefix + sessionId);
		browserRecord.SetKind(s_browserSessionKind);
		browserRecord.SetLookupKey(GetBrowserLookupKey(result.browserKeyHash));
		browserRecord.SetExpiresAt(recordExpiresAt);
		browserRecord.SetData(sessionId);
		if (!m_recordStore.Insert(browserRecord)){
			SendWarningMessage(0, QStringLiteral("The browser of the session '%1' is not remembered, a front-channel sign-out will not end it").arg(ToText(sessionId)));
		}
	}

	return true;
}


QString CExternalLoginControllerComp::EndSession(const QByteArray& sessionId) const
{
	CExternalLoginRecord record;
	if (sessionId.isEmpty() || !m_recordStore.Take(sessionId, record) || record.GetKind() != s_sessionKind){
		return QString();
	}

	ForgetSession(sessionId);

	const QJsonObject data = QJsonDocument::fromJson(record.GetData()).object();

	ProviderEntry entry;
	if (!FindProvider(data.value(QStringLiteral("providerId")).toString().toUtf8(), entry)){
		return QString();
	}

	Endpoints endpoints;
	QString errorMessage;
	if (!ResolveEndpoints(*entry.providerPtr, endpoints, errorMessage) || endpoints.endSession.isEmpty()){
		return QString();
	}

	QUrlQuery query;
	const QString idToken = data.value(QStringLiteral("idToken")).toString();
	if (!idToken.isEmpty()){
		query.addQueryItem(QStringLiteral("id_token_hint"), idToken);
	}
	query.addQueryItem(QStringLiteral("client_id"), ToText(entry.providerPtr->GetClientId()));

	const QString postLogoutRedirectUrl = GetPostLogoutRedirectUrl();
	if (!postLogoutRedirectUrl.isEmpty()){
		query.addQueryItem(QStringLiteral("post_logout_redirect_uri"), postLogoutRedirectUrl);
	}

	QUrl url(endpoints.endSession);
	QUrlQuery endpointQuery(url);
	for (const QPair<QString, QString>& item : query.queryItems(QUrl::FullyDecoded)){
		endpointQuery.addQueryItem(item.first, item.second);
	}
	url.setQuery(endpointQuery);

	return url.toString(QUrl::FullyEncoded);
}


bool CExternalLoginControllerComp::HandleBackchannelLogout(const QByteArray& logoutToken, QByteArrayList& sessionIds, QString& errorMessage) const
{
	sessionIds.clear();

	imtcrypt::CJsonWebSignature::Token token;
	if (!imtcrypt::CJsonWebSignature::Parse(logoutToken, token, &errorMessage)){
		return false;
	}

	// The providers are found by the issuer; their keys and client IDs decide which one the token is for.
	// Several providers can share an issuer (several app registrations of one tenant).
	const QString issuer = token.payload.value(QStringLiteral("iss")).toString();
	const ProviderEntries candidates = FindProvidersByIssuer(issuer, token.payload.value(QStringLiteral("tid")).toString());
	if (candidates.isEmpty()){
		errorMessage = QStringLiteral("The logout token was issued by an unknown issuer");

		return false;
	}

	ProviderEntry entry;
	QJsonObject claims;
	QJsonObject header;
	for (const ProviderEntry& candidate : candidates){
		Endpoints endpoints;
		QJsonObject candidateClaims;
		QJsonObject candidateHeader;

		// The token arrives from the network, not over the connection to the provider: its signature is always verified
		if (!ResolveEndpoints(*candidate.providerPtr, endpoints, errorMessage) ||
					!VerifyTokenSignature(*candidate.providerPtr, endpoints, logoutToken, candidateClaims, candidateHeader, errorMessage)){
			continue;
		}

		// OpenID Connect Back-Channel Logout 1.0, 2.6
		if (!IsAudienceValid(candidateClaims, ToText(candidate.providerPtr->GetClientId()))){
			errorMessage = QStringLiteral("The logout token was issued for another client");

			continue;
		}

		entry = candidate;
		claims = candidateClaims;
		header = candidateHeader;

		break;
	}

	if (entry.providerPtr == nullptr){
		return false;
	}

	const IExternalOidcProvider& provider = *entry.providerPtr;

	const qint64 now = QDateTime::currentSecsSinceEpoch();
	const QJsonValue issuedAtValue = claims.value(QStringLiteral("iat"));
	const qint64 issuedAt = issuedAtValue.toVariant().toLongLong();
	if (issuedAtValue.isUndefined() || issuedAt > now + s_clockSkewSecs || issuedAt + s_logoutTokenMaxAgeSecs < now){
		errorMessage = QStringLiteral("The logout token has no valid issue time");

		return false;
	}

	const QJsonValue expiresAtValue = claims.value(QStringLiteral("exp"));
	if (!expiresAtValue.isUndefined() && expiresAtValue.toVariant().toLongLong() + s_clockSkewSecs < now){
		errorMessage = QStringLiteral("The logout token has expired");

		return false;
	}

	if (!claims.value(QStringLiteral("events")).toObject().contains(s_backchannelLogoutEvent)){
		errorMessage = QStringLiteral("The token is not a logout token");

		return false;
	}

	if (claims.contains(QStringLiteral("nonce"))){
		errorMessage = QStringLiteral("A logout token must not contain a nonce");

		return false;
	}

	const QString typeHeader = header.value(QStringLiteral("typ")).toString();
	if (!typeHeader.isEmpty() && typeHeader.compare(QStringLiteral("logout+jwt"), Qt::CaseInsensitive) != 0 && typeHeader.compare(QStringLiteral("JWT"), Qt::CaseInsensitive) != 0){
		errorMessage = QStringLiteral("The token type '%1' is not a logout token").arg(typeHeader);

		return false;
	}

	// The signed claims are checked again: the issuer of the parsed token only chose the provider
	const QString tenantId = claims.value(QStringLiteral("tid")).toString();
	if (!IsTenantAccepted(provider, tenantId) || !IsIssuerAccepted(provider, claims.value(QStringLiteral("iss")).toString(), tenantId)){
		errorMessage = QStringLiteral("The logout token was issued by an unknown issuer");

		return false;
	}

	const QString subject = ReadSubject(provider, claims);
	const QString providerSessionId = claims.value(QStringLiteral("sid")).toString();
	if (subject.isEmpty() && providerSessionId.isEmpty()){
		errorMessage = QStringLiteral("The logout token names neither an account nor a session");

		return false;
	}

	// A token is used once: its ID is kept as long as a token of that age is accepted
	const QString tokenId = claims.value(QStringLiteral("jti")).toString();
	if (tokenId.isEmpty()){
		errorMessage = QStringLiteral("The logout token has no ID");

		return false;
	}

	CExternalLoginRecord tokenRecord;
	tokenRecord.SetId(QByteArrayLiteral("jti:") + ToHash(provider.GetProviderId() + '\n' + tokenId.toUtf8()));
	tokenRecord.SetKind(s_logoutTokenKind);
	tokenRecord.SetLookupKey(provider.GetProviderId());
	tokenRecord.SetExpiresAt(QDateTime::currentDateTimeUtc().addSecs(s_logoutTokenMaxAgeSecs + 2 * s_clockSkewSecs));
	if (!m_recordStore.Insert(tokenRecord)){
		errorMessage = QStringLiteral("The logout token was already used");

		return false;
	}

	const QByteArray providerId = provider.GetProviderId();

	bool isRead = true;
	QByteArrayList candidateIds;
	if (!providerSessionId.isEmpty()){
		const CExternalLoginRecordStore::Records records = m_recordStore.FindByLookupKey(
					s_providerSessionKind, GetProviderSessionLookupKey(providerId, providerSessionId), &isRead);
		for (const CExternalLoginRecord& record : records){
			candidateIds.append(record.GetData());
		}
	}
	else{
		const CExternalLoginRecordStore::Records records = m_recordStore.FindByLookupKey(
					s_sessionKind, GetSessionLookupKey(providerId, subject), &isRead);
		for (const CExternalLoginRecord& record : records){
			candidateIds.append(record.GetId());
		}
	}

	if (!isRead){
		// The provider sends the token again: it must not be refused as used then
		m_recordStore.Remove(tokenRecord.GetId());

		errorMessage = QStringLiteral("The sessions of the account cannot be read");

		return false;
	}

	for (const QByteArray& sessionId : candidateIds){
		CExternalLoginRecord sessionRecord;
		if (!m_recordStore.Get(sessionId, sessionRecord) || sessionRecord.GetKind() != s_sessionKind){
			continue;
		}

		const QJsonObject data = QJsonDocument::fromJson(sessionRecord.GetData()).object();
		if (data.value(QStringLiteral("providerId")).toString().toUtf8() != providerId){
			continue;
		}

		// With sid and sub the session must belong to that account
		if (!subject.isEmpty() && data.value(QStringLiteral("subject")).toString() != subject){
			continue;
		}

		m_recordStore.Remove(sessionId);
		ForgetSession(sessionId);

		sessionIds.append(sessionId);
	}

	SendInfoMessage(0, QStringLiteral("The provider '%1' signed out %2 session(s)").arg(ToText(providerId)).arg(sessionIds.count()));

	return true;
}


bool CExternalLoginControllerComp::HandleFrontchannelLogout(
			const QByteArray& browserKey,
			const QString& issuer,
			const QString& providerSessionId,
			QByteArrayList& sessionIds,
			QString& errorMessage) const
{
	sessionIds.clear();

	// The request comes from any browser: only a secret it holds names sessions, the browser key or the provider session
	QByteArrayList candidateIds;
	bool isRead = true;

	if (!browserKey.isEmpty()){
		const CExternalLoginRecordStore::Records records = m_recordStore.FindByLookupKey(
					s_browserSessionKind, GetBrowserLookupKey(ExternalHttp::HashBrowserKey(browserKey)), &isRead);
		for (const CExternalLoginRecord& record : records){
			candidateIds.append(record.GetData());
		}
	}

	if (!issuer.isEmpty() && !providerSessionId.isEmpty()){
		// Every provider of the issuer: several app registrations of one tenant share it
		const ProviderEntries entries = CollectProviders();
		for (const ProviderEntry& candidate : entries){
			// The tenant is not sent: an issuer with "{tenantid}" is completed with each allowed tenant
			const QStringList tenantIds = candidate.providerPtr->GetTenantIds();
			bool isAccepted = IsIssuerAccepted(*candidate.providerPtr, issuer, QString());
			for (const QString& tenantId : tenantIds){
				isAccepted = isAccepted || IsIssuerAccepted(*candidate.providerPtr, issuer, tenantId);
			}

			if (isAccepted){
				const QByteArray providerId = candidate.providerPtr->GetProviderId();

				bool isProviderSessionRead = true;
				const CExternalLoginRecordStore::Records records = m_recordStore.FindByLookupKey(
							s_providerSessionKind, GetProviderSessionLookupKey(providerId, providerSessionId), &isProviderSessionRead);
				for (const CExternalLoginRecord& record : records){
					candidateIds.append(record.GetData());
				}

				isRead = isRead && isProviderSessionRead;
			}
		}
	}

	if (!isRead){
		errorMessage = QStringLiteral("The sessions of the browser cannot be read");

		return false;
	}

	for (const QByteArray& sessionId : std::as_const(candidateIds)){
		if (sessionIds.contains(sessionId)){
			continue;
		}

		CExternalLoginRecord sessionRecord;
		if (!m_recordStore.Take(sessionId, sessionRecord) || sessionRecord.GetKind() != s_sessionKind){
			continue;
		}

		ForgetSession(sessionId);

		sessionIds.append(sessionId);
	}

	if (!sessionIds.isEmpty()){
		SendInfoMessage(0, QStringLiteral("A front-channel sign-out ended %1 session(s)").arg(sessionIds.count()));
	}

	return true;
}


IExternalLoginController::AccountSyncResult CExternalLoginControllerComp::SynchronizeAccounts() const
{
	AccountSyncResult result;

	const ProviderEntries entries = CollectProviders();
	for (const ProviderEntry& entry : entries){
		const IExternalDirectory* directoryPtr = FindDirectory(*entry.providerPtr);
		if (directoryPtr != nullptr && !SynchronizeProviderAccounts(*entry.providerPtr, *directoryPtr, result)){
			result.isComplete = false;
		}
	}

	return result;
}


// reimplemented (imtauth::IExternalLoginCallbackHandler)

bool CExternalLoginControllerComp::HandleCallback(
			const QByteArray& state,
			const QByteArray& code,
			const QString& providerError,
			QString& message,
			QByteArray& browserKey) const
{
	browserKey.clear();

	RemoveExpiredRecords();

	// The state is single-use: a replayed redirect finds nothing
	bool isRead = true;
	const CExternalLoginRecordStore::Records records = m_recordStore.FindByLookupKey(s_loginKind, GetStateLookupKey(state), &isRead);

	QByteArray recordId;
	PendingLogin login;
	for (const CExternalLoginRecord& record : records){
		PendingLogin candidate;
		if (DeserializeLogin(record.GetData(), candidate) && candidate.state == state && candidate.result.status == LS_PENDING){
			recordId = record.GetId();
			login = candidate;

			break;
		}
	}

	if (recordId.isEmpty()){
		message = isRead ?
					QStringLiteral("The sign-in request is unknown or has expired. Please start the sign-in again.") :
					QStringLiteral("The sign-in cannot be completed at the moment. Please start the sign-in again.");

		return false;
	}

	// The state is cleared before the provider is asked, so a second callback with it finds nothing
	login.state.clear();
	CExternalLoginRecord record;
	record.SetId(recordId);
	record.SetKind(s_loginKind);
	record.SetExpiresAt(login.expiresAt);
	record.SetData(SerializeLogin(login));
	if (!m_recordStore.Update(record)){
		message = QStringLiteral("The sign-in cannot be completed at the moment. Please start the sign-in again.");

		return false;
	}

	LoginResult result;

	ProviderEntry entry;
	const bool isProviderFound = FindProvider(login.providerId, entry);
	const QString providerName = isProviderFound ? entry.providerPtr->GetProviderName() : ToText(login.providerId);
	if (!isProviderFound){
		result = CreateFailedResult(QStringLiteral("The sign-in provider is no longer available."));
	}
	else if (!providerError.isEmpty()){
		if (providerError == QStringLiteral("access_denied") || providerError == QStringLiteral("user_cancelled_authorize")){
			result = CreateFailedResult(QStringLiteral("The sign-in with %1 was cancelled.").arg(providerName));
		}
		else{
			result = CreateFailedResult(QStringLiteral("%1 rejected the sign-in (%2).").arg(providerName, providerError));
		}
	}
	else if (code.isEmpty()){
		result = CreateFailedResult(QStringLiteral("%1 returned no authorization code.").arg(providerName));
	}
	else{
		ExternalAccount account;
		QString errorMessage;
		if (RequestAccount(*entry.providerPtr, login, code, account, errorMessage)){
			result = ResolveUser(entry, login, account);
			result.isMultiFactorAuthenticated = account.isMultiFactorAuthenticated;
			result.subject = account.subject;
			result.providerSessionId = account.providerSessionId;
			result.idToken = account.idToken;

			if (result.status == LS_SIGNED_IN){
				// The browser keeps the key, the store only its hash
				browserKey = CreateRandomString();
				result.browserKeyHash = ExternalHttp::HashBrowserKey(browserKey);
			}
		}
		else{
			SendErrorMessage(0, QStringLiteral("Sign-in with '%1' failed: %2").arg(ToText(login.providerId), errorMessage));

			result = CreateFailedResult(QStringLiteral("The sign-in with %1 could not be completed. Please try again.").arg(providerName));
		}
	}

	result.productId = login.productId;
	result.providerId = login.providerId;

	login.result = result;
	record.SetData(SerializeLogin(login));
	if (!m_recordStore.Update(record)){
		SendErrorMessage(0, QStringLiteral("The result of the sign-in with '%1' cannot be stored").arg(ToText(login.providerId)));
		message = QStringLiteral("The sign-in cannot be completed at the moment. Please start the sign-in again.");
		browserKey.clear();

		return false;
	}

	switch (result.status){
	case LS_SIGNED_IN:
		message = QStringLiteral("You are signed in. Return to the application to continue.");
		return true;

	case LS_LINKED:
		message = QStringLiteral("The %1 account is linked. Return to the application to continue.").arg(providerName);
		return true;

	default:
		message = result.message;
		return false;
	}
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CExternalLoginControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_recordStore.SetCollection(m_recordCollectionCompPtr.IsValid() ? m_recordCollectionCompPtr.GetPtr() : nullptr);
}


// private methods

CExternalLoginControllerComp::ProviderEntries CExternalLoginControllerComp::CollectProviders() const
{
	ProviderEntries retVal;
	QSet<QByteArray> providerIds;

	auto addProvider = [this, &retVal, &providerIds](const IExternalOidcProvider* providerPtr, const IExternalOidcProviderSharedPtr& ownerPtr){
		if (providerPtr == nullptr || providerPtr->GetClientId().isEmpty()){
			return;
		}

		const QByteArray providerId = providerPtr->GetProviderId();

		QString reason;
		if (providerIds.contains(providerId)){
			reason = QStringLiteral("another provider has the same ID");
		}
		else if (!IsProviderUsable(*providerPtr, &reason)){
			// reason set
		}

		if (!reason.isEmpty()){
			// Reported once per reason, not at every sign-in page
			QMutexLocker locker(&m_cacheMutex);
			if (m_reportedProviderProblems.value(providerId) != reason){
				m_reportedProviderProblems.insert(providerId, reason);
				locker.unlock();

				SendErrorMessage(0, QStringLiteral("The sign-in provider '%1' is not offered: %2").arg(ToText(providerId), reason));
			}

			return;
		}

		providerIds.insert(providerId);

		ProviderEntry entry;
		entry.providerPtr = providerPtr;
		entry.ownerPtr = ownerPtr;
		retVal.append(entry);
	};

	for (int i = 0; i < m_providersCompPtr.GetCount(); ++i){
		addProvider(m_providersCompPtr[i], IExternalOidcProviderSharedPtr());
	}

	if (m_providerListCompPtr.IsValid()){
		const IExternalOidcProviderList::Providers providers = m_providerListCompPtr->GetProviders();
		for (const IExternalOidcProviderSharedPtr& providerPtr : providers){
			addProvider(providerPtr.GetPtr(), providerPtr);
		}
	}

	return retVal;
}


bool CExternalLoginControllerComp::FindProvider(const QByteArray& providerId, ProviderEntry& entry) const
{
	if (providerId.isEmpty()){
		return false;
	}

	const ProviderEntries entries = CollectProviders();
	for (const ProviderEntry& candidate : entries){
		if (candidate.providerPtr->GetProviderId() == providerId){
			entry = candidate;

			return true;
		}
	}

	return false;
}


bool CExternalLoginControllerComp::IsProviderUsable(const IExternalOidcProvider& provider, QString* reasonPtr) const
{
	QString reason;

	const QStringList issuers = provider.GetIssuers();
	const bool hasIssuer = !issuers.isEmpty() && !issuers.first().trimmed().isEmpty();
	const bool isIssuerTemplate = hasIssuer && issuers.first().contains(s_tenantPlaceholder);
	const bool canDiscover = provider.IsDiscoveryEnabled() && hasIssuer && !isIssuerTemplate;

	if (provider.IsOpenIdConnect() && !hasIssuer){
		// Without issuer the 'iss' claim cannot be checked, and neither can the keys be found
		reason = QStringLiteral("no issuer is set");
	}
	else if (isIssuerTemplate && provider.GetTenantIds().isEmpty()){
		// Several tenants without a list would let every organization of the cloud sign in
		reason = QStringLiteral("no allowed tenants are set");
	}
	else if ((provider.GetAuthorizationEndpoint().isEmpty() || provider.GetTokenEndpoint().isEmpty()) && !canDiscover){
		reason = QStringLiteral("the authorization or the token endpoint is not set");
	}
	else if (provider.IsOpenIdConnect() && *m_verifyIdTokenSignatureAttrPtr && provider.GetJwksUri().isEmpty() && !canDiscover){
		reason = QStringLiteral("the keys of the provider (JwksUri) are not set");
	}

	if (reasonPtr != nullptr){
		*reasonPtr = reason;
	}

	return reason.isEmpty();
}


IExternalLoginController::ProviderInfo CExternalLoginControllerComp::CreateProviderInfo(const IExternalOidcProvider& provider)
{
	ProviderInfo retVal;
	retVal.id = provider.GetProviderId();
	retVal.name = provider.GetProviderName();
	retVal.type = provider.GetProviderType();

	return retVal;
}


QString CExternalLoginControllerComp::GetCallbackUrl() const
{
	if (m_callbackUrlParamCompPtr.IsValid()){
		const QString callbackUrl = m_callbackUrlParamCompPtr->GetText().trimmed();
		if (!callbackUrl.isEmpty()){
			return callbackUrl;
		}
	}

	return *m_callbackUrlAttrPtr;
}


QString CExternalLoginControllerComp::GetPostLogoutRedirectUrl() const
{
	if (m_postLogoutRedirectUrlParamCompPtr.IsValid()){
		const QString url = m_postLogoutRedirectUrlParamCompPtr->GetText().trimmed();
		if (!url.isEmpty()){
			return url;
		}
	}

	return m_postLogoutRedirectUrlAttrPtr.IsValid() ? (*m_postLogoutRedirectUrlAttrPtr).trimmed() : QString();
}


bool CExternalLoginControllerComp::ResolveEndpoints(const IExternalOidcProvider& provider, Endpoints& endpoints, QString& errorMessage) const
{
	endpoints.authorization = provider.GetAuthorizationEndpoint();
	endpoints.token = provider.GetTokenEndpoint();
	endpoints.userInfo = provider.GetUserInfoEndpoint();
	endpoints.jwks = provider.GetJwksUri();
	endpoints.endSession = provider.GetEndSessionEndpoint();

	const bool isKeySetNeeded = provider.IsOpenIdConnect() && endpoints.jwks.isEmpty();
	const bool isComplete = !endpoints.authorization.isEmpty() && !endpoints.token.isEmpty() && !isKeySetNeeded && !endpoints.endSession.isEmpty();
	const QStringList issuers = provider.GetIssuers();
	if (isComplete || !provider.IsDiscoveryEnabled() || issuers.isEmpty() || issuers.first().contains(s_tenantPlaceholder)){
		if (endpoints.authorization.isEmpty() || endpoints.token.isEmpty()){
			errorMessage = QStringLiteral("The authorization or the token endpoint is not set");

			return false;
		}

		return true;
	}

	QJsonObject document;
	QString discoveryError;
	const bool isDiscovered = ReadDiscoveryDocument(issuers.first(), document, discoveryError);

	auto takeEndpoint = [&document](QString& endpoint, const QString& name){
		if (endpoint.isEmpty()){
			const QString url = document.value(name).toString();
			if (IsAllowedEndpoint(url)){
				endpoint = url;
			}
		}
	};

	takeEndpoint(endpoints.authorization, QStringLiteral("authorization_endpoint"));
	takeEndpoint(endpoints.token, QStringLiteral("token_endpoint"));
	takeEndpoint(endpoints.userInfo, QStringLiteral("userinfo_endpoint"));
	takeEndpoint(endpoints.jwks, QStringLiteral("jwks_uri"));
	takeEndpoint(endpoints.endSession, QStringLiteral("end_session_endpoint"));

	// Only the sign-out endpoint is optional; the others are needed for every sign-in
	if (endpoints.authorization.isEmpty() || endpoints.token.isEmpty() || (provider.IsOpenIdConnect() && *m_verifyIdTokenSignatureAttrPtr && endpoints.jwks.isEmpty())){
		errorMessage = isDiscovered ?
					QStringLiteral("The discovery document of '%1' lacks an endpoint").arg(issuers.first()) :
					discoveryError;

		return false;
	}

	return true;
}


bool CExternalLoginControllerComp::ReadDiscoveryDocument(const QString& issuer, QJsonObject& document, QString& errorMessage) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();

	CachedDocument cachedDocument;
	{
		QMutexLocker locker(&m_cacheMutex);
		cachedDocument = m_discoveryDocuments.value(issuer);
	}

	if (cachedDocument.fetchedAt.isValid() && cachedDocument.fetchedAt.addSecs(*m_metadataCacheTimeAttrPtr) > now){
		document = cachedDocument.document;

		return true;
	}

	if (cachedDocument.failedAt.isValid() && cachedDocument.failedAt.addSecs(s_discoveryRetrySecs) > now){
		if (cachedDocument.fetchedAt.isValid()){
			document = cachedDocument.document;

			return true;
		}

		errorMessage = cachedDocument.failure;

		return false;
	}

	auto rememberFailure = [this, &issuer, &now](const QString& failure){
		QMutexLocker locker(&m_cacheMutex);
		CachedDocument& entry = m_discoveryDocuments[issuer];
		entry.failedAt = now;
		entry.failure = failure;
	};

	QString url = issuer;
	while (url.endsWith(QLatin1Char('/'))){
		url.chop(1);
	}
	url += QStringLiteral("/.well-known/openid-configuration");

	QJsonObject response;
	if (!SendRequest(url, QByteArray(), QByteArray(), response, errorMessage)){
		if (cachedDocument.fetchedAt.isValid()){
			// The provider is down: the last document is still the best knowledge of its endpoints
			SendWarningMessage(0, QStringLiteral("The discovery document of '%1' cannot be read, the cached one is used: %2").arg(issuer, errorMessage));
			rememberFailure(errorMessage);
			document = cachedDocument.document;

			return true;
		}

		rememberFailure(errorMessage);

		return false;
	}

	// OpenID Connect Discovery 1.0, 4.3: the document must name exactly the issuer it was read from
	if (response.value(QStringLiteral("issuer")).toString() != issuer){
		errorMessage = QStringLiteral("The discovery document of '%1' names another issuer").arg(issuer);
		rememberFailure(errorMessage);

		return false;
	}

	cachedDocument.document = response;
	cachedDocument.fetchedAt = now;
	cachedDocument.failedAt = QDateTime();
	cachedDocument.failure.clear();
	{
		QMutexLocker locker(&m_cacheMutex);
		m_discoveryDocuments.insert(issuer, cachedDocument);
	}

	document = response;

	return true;
}


bool CExternalLoginControllerComp::ReadKeys(const QString& jwksUri, bool isRefreshForced, QJsonArray& keys, QString& errorMessage) const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();

	CachedDocument cachedKeySet;
	{
		QMutexLocker locker(&m_cacheMutex);
		cachedKeySet = m_keySets.value(jwksUri);

		if (isRefreshForced){
			// A token with an unknown key ID may announce a rotation, but must not make us ask the provider at every request
			const QDateTime lastForcedRefresh = m_forcedKeyRefreshes.value(jwksUri);
			if (lastForcedRefresh.isValid() && lastForcedRefresh.addSecs(s_minKeyRefreshIntervalSecs) > now){
				isRefreshForced = false;
			}
			else{
				m_forcedKeyRefreshes.insert(jwksUri, now);
			}
		}
	}

	if (!isRefreshForced && cachedKeySet.fetchedAt.isValid() && cachedKeySet.fetchedAt.addSecs(*m_metadataCacheTimeAttrPtr) > now){
		keys = cachedKeySet.document.value(QStringLiteral("keys")).toArray();

		return true;
	}

	QJsonObject response;
	if (!SendRequest(jwksUri, QByteArray(), QByteArray(), response, errorMessage)){
		if (cachedKeySet.fetchedAt.isValid()){
			SendWarningMessage(0, QStringLiteral("The keys of '%1' cannot be read, the cached ones are used: %2").arg(QUrl(jwksUri).host(), errorMessage));
			keys = cachedKeySet.document.value(QStringLiteral("keys")).toArray();

			return true;
		}

		return false;
	}

	if (!response.value(QStringLiteral("keys")).isArray()){
		errorMessage = QStringLiteral("The key set of '%1' has no keys").arg(QUrl(jwksUri).host());

		return false;
	}

	cachedKeySet.document = response;
	cachedKeySet.fetchedAt = now;
	{
		QMutexLocker locker(&m_cacheMutex);
		m_keySets.insert(jwksUri, cachedKeySet);
	}

	keys = response.value(QStringLiteral("keys")).toArray();

	return true;
}


bool CExternalLoginControllerComp::VerifyTokenSignature(
			const IExternalOidcProvider& provider,
			const Endpoints& endpoints,
			const QByteArray& token,
			QJsonObject& claims,
			QJsonObject& header,
			QString& errorMessage) const
{
	imtcrypt::CJsonWebSignature::Token parsedToken;
	if (!imtcrypt::CJsonWebSignature::Parse(token, parsedToken, &errorMessage)){
		return false;
	}

	if (endpoints.jwks.isEmpty()){
		errorMessage = QStringLiteral("The keys of '%1' are unknown").arg(ToText(provider.GetProviderId()));

		return false;
	}

	QJsonArray keys;
	if (!ReadKeys(endpoints.jwks, false, keys, errorMessage)){
		return false;
	}

	bool isKeyFound = false;
	QString verifyError;
	if (!imtcrypt::CJsonWebSignature::Verify(parsedToken, keys, &verifyError, &isKeyFound)){
		// Only a key ID that is not in the key set announces a rotation; any other failure would only make us ask
		// the provider again, and use up the allowed refreshes before a real rotation
		const QJsonValue keyId = parsedToken.header.value(QStringLiteral("kid"));
		bool isKeyIdKnown = false;
		for (const QJsonValue& key : std::as_const(keys)){
			if (key.toObject().value(QStringLiteral("kid")) == keyId){
				isKeyIdKnown = true;
			}
		}

		if (isKeyFound || !keyId.isString() || isKeyIdKnown){
			errorMessage = verifyError;

			return false;
		}

		// The provider may have rotated its keys since they were read
		if (!ReadKeys(endpoints.jwks, true, keys, errorMessage) || !imtcrypt::CJsonWebSignature::Verify(parsedToken, keys, &errorMessage)){
			return false;
		}
	}

	claims = parsedToken.payload;
	header = parsedToken.header;

	return true;
}


bool CExternalLoginControllerComp::RequestAccount(
			const IExternalOidcProvider& provider,
			const PendingLogin& login,
			const QByteArray& code,
			ExternalAccount& account,
			QString& errorMessage) const
{
	Endpoints endpoints;
	if (!ResolveEndpoints(provider, endpoints, errorMessage)){
		return false;
	}

	QUrlQuery tokenQuery;
	tokenQuery.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
	tokenQuery.addQueryItem(QStringLiteral("code"), ToText(code));
	tokenQuery.addQueryItem(QStringLiteral("redirect_uri"), login.callbackUrl);
	if (!ExternalHttp::AddClientAuthentication(provider, endpoints.token, tokenQuery, errorMessage)){
		return false;
	}

	if (!login.codeVerifier.isEmpty()){
		tokenQuery.addQueryItem(QStringLiteral("code_verifier"), QString::fromLatin1(login.codeVerifier));
	}

	const QByteArray postData = ExternalHttp::CreateFormBody(tokenQuery);

	QJsonObject tokenResponse;
	if (!SendRequest(endpoints.token, postData, QByteArray(), tokenResponse, errorMessage)){
		return false;
	}

	const QByteArray accessToken = tokenResponse.value(QStringLiteral("access_token")).toString().toUtf8();

	QJsonObject claims;
	if (provider.IsOpenIdConnect()){
		const QString idToken = tokenResponse.value(QStringLiteral("id_token")).toString();
		if (!ReadIdTokenClaims(provider, endpoints, login, idToken, claims, errorMessage)){
			return false;
		}

		account.idToken = idToken;
		account.providerSessionId = claims.value(QStringLiteral("sid")).toString();
		account.isMultiFactorAuthenticated = IsMultiFactorAuthenticated(provider, claims);
	}

	const QString userInfoEndpoint = endpoints.userInfo;
	if (!userInfoEndpoint.isEmpty()){
		if (accessToken.isEmpty()){
			errorMessage = QStringLiteral("The token response contains no access token");

			return false;
		}

		QJsonObject userInfo;
		if (!SendRequest(userInfoEndpoint, QByteArray(), accessToken, userInfo, errorMessage)){
			return false;
		}

		static const QRegularExpression s_separators(QStringLiteral("\\s+"));
		const QStringList subjectClaims = provider.GetSubjectClaim().split(s_separators, Qt::SkipEmptyParts);
		for (const QString& subjectClaim : subjectClaims){
			if (claims.contains(subjectClaim) && claims.value(subjectClaim) != userInfo.value(subjectClaim)){
				errorMessage = QStringLiteral("The user info belongs to another account than the ID token");

				return false;
			}
		}

		// The claims of the signed ID token win over the user info
		for (auto claimIter = userInfo.constBegin(); claimIter != userInfo.constEnd(); ++claimIter){
			if (!claims.contains(claimIter.key())){
				claims.insert(claimIter.key(), claimIter.value());
			}
		}
	}

	account.subject = ReadSubject(provider, claims);
	if (account.subject.isEmpty()){
		errorMessage = QStringLiteral("The provider returned no account identifier ('%1')").arg(provider.GetSubjectClaim());

		return false;
	}

	account.email = claims.value(QStringLiteral("email")).toString().trimmed();
	account.name = claims.value(QStringLiteral("name")).toString().trimmed();

	// 'xms_edov' (Entra ID): the domain of the e-mail is verified by the tenant
	account.isEmailVerified =
				!account.email.isEmpty() &&
				(provider.IsEmailVerifiedByProvider() ||
							IsClaimTrue(claims.value(QStringLiteral("email_verified"))) ||
							IsClaimTrue(claims.value(QStringLiteral("xms_edov"))));

	if (account.email.isEmpty()){
		// Entra ID sends the e-mail of a member only as an optional claim; the user name is shown and stored instead,
		// but it is never verified: it neither links nor registers a user
		const QString userName = claims.value(QStringLiteral("preferred_username")).toString().trimmed();
		if (userName.contains(QLatin1Char('@'))){
			account.email = userName;
		}
	}

	const QString groupsClaim = provider.GetGroupsClaim();
	if (!groupsClaim.isEmpty() && claims.contains(groupsClaim)){
		account.isGroupsClaimPresent = true;
		account.groups = ReadGroups(claims.value(groupsClaim));
	}
	else if (!groupsClaim.isEmpty()){
		// OpenID Connect Core 5.6.2 aggregated and distributed claims; Entra ID for more than 200 groups
		const QJsonObject claimNames = claims.value(QStringLiteral("_claim_names")).toObject();
		account.isGroupsOverage = claimNames.contains(groupsClaim) || IsClaimTrue(claims.value(QStringLiteral("hasgroups")));
	}

	if (account.isGroupsOverage){
		const IExternalDirectory* directoryPtr = FindDirectory(provider);
		QString directoryError = QStringLiteral("no directory is configured for the provider");
		QStringList groups;
		if (directoryPtr != nullptr && directoryPtr->ReadGroups(provider, account.subject, groups, directoryError)){
			account.isGroupsClaimPresent = true;
			account.groups = groups;
		}
		else{
			// The groups are kept as they are (see SynchronizeGroups): a failed request takes no membership away
			SendWarningMessage(0, QStringLiteral("The account of '%1' has more groups than the token holds, they cannot be read: %2")
						.arg(ToText(provider.GetProviderId()), directoryError));
		}
	}

	return true;
}


bool CExternalLoginControllerComp::ReadIdTokenClaims(
			const IExternalOidcProvider& provider,
			const Endpoints& endpoints,
			const PendingLogin& login,
			const QString& idToken,
			QJsonObject& claims,
			QString& errorMessage) const
{
	QJsonObject header;
	if (*m_verifyIdTokenSignatureAttrPtr){
		if (!VerifyTokenSignature(provider, endpoints, idToken.toLatin1(), claims, header, errorMessage)){
			return false;
		}
	}
	else{
		// Without verification the token is trusted as it came over TLS from the token endpoint
		// (OpenID Connect Core 3.1.3.7, 6.); the claims are checked all the same
		imtcrypt::CJsonWebSignature::Token token;
		if (!imtcrypt::CJsonWebSignature::Parse(idToken.toLatin1(), token, &errorMessage)){
			errorMessage = QStringLiteral("The token response contains no valid ID token");

			return false;
		}

		claims = token.payload;
	}

	// Microsoft identity platform: "Always check that the tid in a token matches the tenant ID"
	const QString tenantId = claims.value(QStringLiteral("tid")).toString();
	if (!IsTenantAccepted(provider, tenantId)){
		errorMessage = QStringLiteral("The ID token was issued for the tenant '%1', which may not sign in").arg(tenantId);

		return false;
	}

	const QString issuer = claims.value(QStringLiteral("iss")).toString();
	if (!IsIssuerAccepted(provider, issuer, tenantId)){
		errorMessage = QStringLiteral("The ID token was issued by an unexpected issuer '%1'").arg(issuer);

		return false;
	}

	if (!IsAudienceValid(claims, ToText(provider.GetClientId()))){
		errorMessage = QStringLiteral("The ID token was issued for another client");

		return false;
	}

	const qint64 expiresAt = claims.value(QStringLiteral("exp")).toVariant().toLongLong();
	if (expiresAt + s_clockSkewSecs < QDateTime::currentSecsSinceEpoch()){
		errorMessage = QStringLiteral("The ID token has expired");

		return false;
	}

	if (claims.value(QStringLiteral("nonce")).toString().toLatin1() != login.nonce){
		errorMessage = QStringLiteral("The ID token belongs to another sign-in request (nonce mismatch)");

		return false;
	}

	return true;
}


bool CExternalLoginControllerComp::SendRequest(
			const QString& url,
			const QByteArray& postData,
			const QByteArray& bearerToken,
			QJsonObject& response,
			QString& errorMessage) const
{
	ExternalHttp::Request request;
	request.url = url;
	request.body = postData;
	request.bearerToken = bearerToken;
	request.timeout = *m_requestTimeoutAttrPtr;

	return ExternalHttp::SendRequest(request, response, errorMessage);
}


const IExternalDirectory* CExternalLoginControllerComp::FindDirectory(const IExternalOidcProvider& provider) const
{
	for (int i = 0; i < m_directoriesCompPtr.GetCount(); ++i){
		const IExternalDirectory* directoryPtr = m_directoriesCompPtr[i];
		if (directoryPtr != nullptr && directoryPtr->IsDirectoryOf(provider)){
			return directoryPtr;
		}
	}

	return nullptr;
}


CExternalLoginControllerComp::ProviderEntries CExternalLoginControllerComp::FindProvidersByIssuer(const QString& issuer, const QString& tenantId) const
{
	ProviderEntries retVal;
	if (issuer.isEmpty()){
		return retVal;
	}

	const ProviderEntries entries = CollectProviders();
	for (const ProviderEntry& candidate : entries){
		if (candidate.providerPtr->IsOpenIdConnect() && IsIssuerAccepted(*candidate.providerPtr, issuer, tenantId)){
			retVal.append(candidate);
		}
	}

	return retVal;
}


void CExternalLoginControllerComp::ForgetSession(const QByteArray& sessionId) const
{
	m_recordStore.Remove(s_providerSessionPrefix + sessionId);
	m_recordStore.Remove(s_browserSessionPrefix + sessionId);
}


IExternalLoginController::LoginResult CExternalLoginControllerComp::ResolveUser(
			const ProviderEntry& entry,
			const PendingLogin& login,
			const ExternalAccount& account) const
{
	const IExternalOidcProvider& provider = *entry.providerPtr;
	const QByteArray providerId = provider.GetProviderId();

	IExternalIdentitySharedPtr identityPtr = m_identityManagerCompPtr->FindIdentity(providerId, account.subject);
	if (identityPtr.IsValid() && !GetUser(identityPtr->GetUserId()).IsValid()){
		// The user was deleted, the account is free again.
		m_identityManagerCompPtr->RemoveIdentity(identityPtr->GetId());
		identityPtr.Reset();
	}

	if (!login.linkUserId.isEmpty()){
		if (identityPtr.IsValid()){
			if (identityPtr->GetUserId() != login.linkUserId){
				return CreateFailedResult(QStringLiteral("This %1 account is already linked to another user.").arg(provider.GetProviderName()));
			}

			LoginResult result;
			result.status = LS_LINKED;
			result.userId = login.linkUserId;

			return result;
		}

		return LinkAccount(provider, login.linkUserId, account);
	}

	LoginResult result;

	// The e-mail of the account names a user only if the provider may vouch for its domain, and only if the
	// organization of the domain does not sign in with another provider
	const bool isEmailUsable = account.isEmailVerified && IsEmailDomainOfProvider(entry, account.email);
	QString refusal = GetRequiredProviderRefusal(provider, account.email);
	if (!refusal.isEmpty()){
		return CreateFailedResult(refusal);
	}

	if (identityPtr.IsValid()){
		const QByteArray userId = identityPtr->GetUserId();

		IUserInfoSharedPtr userPtr = GetUser(userId);
		if (!userPtr.IsValid() || !userPtr->IsEnabled()){
			return CreateFailedResult(QStringLiteral("This account has been deactivated. Please contact your administrator."));
		}

		refusal = GetRequiredProviderRefusal(provider, userPtr->GetMail());
		if (!refusal.isEmpty()){
			return CreateFailedResult(refusal);
		}

		m_identityManagerCompPtr->RegisterSignIn(identityPtr->GetId(), account.email);

		result.status = LS_SIGNED_IN;
		result.userId = userId;
	}
	else if (*m_linkByVerifiedEmailAttrPtr && isEmailUsable){
		bool isRead = true;
		const QByteArrayList userIds = UserIdentifiers::FindUsersByMail(*m_userCollectionCompPtr, account.email, &isRead);
		if (!isRead){
			SendErrorMessage(0, QStringLiteral("The %1 account '%2' is not linked: the users cannot be read").arg(provider.GetProviderName(), account.email));

			return CreateFailedResult(QStringLiteral("The user could not be found."));
		}

		IUserInfoSharedPtr userPtr = (userIds.count() == 1) ? GetUser(userIds.first()) : IUserInfoSharedPtr();
		if (userPtr.IsValid() && IsSuperuser(userIds.first(), *userPtr)){
			// The superuser links the account in the profile: an e-mail is no proof strong enough for that account
			SendWarningMessage(0, QStringLiteral("The %1 account '%2' is not linked by its e-mail: the user is the superuser").arg(provider.GetProviderName(), account.email));
		}
		else if (userIds.count() == 1){
			if (userPtr.IsValid() && !userPtr->IsEnabled()){
				return CreateFailedResult(QStringLiteral("This account has been deactivated. Please contact your administrator."));
			}

			refusal = userPtr.IsValid() ? GetRequiredProviderRefusal(provider, userPtr->GetMail()) : QString();
			if (!refusal.isEmpty()){
				return CreateFailedResult(refusal);
			}

			result = LinkAccount(provider, userIds.first(), account);
			if (result.status != LS_LINKED){
				return result;
			}

			result.status = LS_SIGNED_IN;
		}
		else if (userIds.count() > 1){
			SendWarningMessage(0, QStringLiteral("The %1 account '%2' is not linked: %3 users have this e-mail").arg(provider.GetProviderName(), account.email).arg(userIds.count()));
		}
	}

	if (result.status != LS_SIGNED_IN){
		if (*m_allowRegistrationAttrPtr && isEmailUsable){
			result = RegisterUser(provider, login, account);
			if (result.status != LS_SIGNED_IN){
				return result;
			}
		}
		else{
			return CreateFailedResult(
						QStringLiteral("No user is linked to this %1 account. Sign in with your password and link the account in your profile, or contact your administrator.")
						.arg(provider.GetProviderName()));
		}
	}

	// The groups follow the provider at every sign-in; a membership that cannot be taken away refuses the sign-in
	QString groupError;
	if (!SynchronizeGroups(provider, result.userId, account, groupError)){
		SendErrorMessage(0, QStringLiteral("The groups of the user '%1' cannot be taken over from '%2': %3").arg(ToText(result.userId), ToText(providerId), groupError));

		return CreateFailedResult(QStringLiteral("The sign-in with %1 could not be completed. Please contact your administrator.").arg(provider.GetProviderName()));
	}

	return result;
}


IExternalLoginController::LoginResult CExternalLoginControllerComp::LinkAccount(
			const IExternalOidcProvider& provider,
			const QByteArray& userId,
			const ExternalAccount& account) const
{
	const QByteArray providerId = provider.GetProviderId();

	if (!GetUser(userId).IsValid()){
		return CreateFailedResult(QStringLiteral("The user does not exist."));
	}

	// One account per provider and user keeps unlinking by provider unambiguous.
	const IExternalIdentityManager::Identities identities = m_identityManagerCompPtr->GetUserIdentities(userId);
	for (const IExternalIdentitySharedPtr& identityPtr : identities){
		if (identityPtr->GetProviderId() == providerId){
			return CreateFailedResult(QStringLiteral("Another %1 account is already linked to this user. Unlink it in the profile first.").arg(provider.GetProviderName()));
		}
	}

	if (m_identityManagerCompPtr->LinkIdentity(userId, providerId, account.subject, account.email).isEmpty()){
		return CreateFailedResult(QStringLiteral("The %1 account could not be linked.").arg(provider.GetProviderName()));
	}

	SendInfoMessage(0, QStringLiteral("The %1 account '%2' was linked to the user '%3'").arg(provider.GetProviderName(), account.email, ToText(userId)));

	LoginResult result;
	result.status = LS_LINKED;
	result.userId = userId;

	return result;
}


IExternalLoginController::LoginResult CExternalLoginControllerComp::RegisterUser(
			const IExternalOidcProvider& provider,
			const PendingLogin& login,
			const ExternalAccount& account) const
{
	if (!m_userFactoryCompPtr.IsValid()){
		SendErrorMessage(0, QStringLiteral("AllowRegistration is set, but the user factory is not configured"));

		return CreateFailedResult(QStringLiteral("The user could not be created."));
	}

	const QByteArray userLogin = account.email.toUtf8();
	if (IsLoginUsed(userLogin)){
		return CreateFailedResult(QStringLiteral("A user with the login '%1' already exists. Please contact your administrator.").arg(account.email));
	}

	// An e-mail names one account, so it can sign in and recover the password
	QString mailError;
	if (!UserIdentifiers::IsMailAvailable(*m_userCollectionCompPtr, account.email, QByteArray(), mailError)){
		return CreateFailedResult(QStringLiteral("A user with the e-mail '%1' already exists. Please contact your administrator.").arg(account.email));
	}

	IUserInfoUniquePtr userPtr = m_userFactoryCompPtr.CreateInstance();
	imtbase::IIdentifiable* identifiablePtr = dynamic_cast<imtbase::IIdentifiable*>(userPtr.GetPtr());
	if (!userPtr.IsValid() || identifiablePtr == nullptr){
		return CreateFailedResult(QStringLiteral("The user could not be created."));
	}

	const QByteArray userId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	const QString userName = account.name.isEmpty() ? account.email : account.name;

	// No system info: the user has no password and signs in with the external account only.
	identifiablePtr->SetObjectUuid(userId);
	userPtr->SetId(userLogin);
	userPtr->SetName(userName);
	userPtr->SetMail(account.email);
	userPtr->SetEnabled(true);

	if (m_roleCollectionCompPtr.IsValid() && !login.productId.isEmpty()){
		// The roles of the product are the candidates for its default role
		const imtbase::ICollectionInfo::Ids roleIds = CollectionSelection::SelectIds(
					*m_roleCollectionCompPtr, CollectionSelection::ColumnEquals("ProductId", login.productId), {"ProductId"});
		for (const QByteArray& roleId : roleIds){
			imtbase::IObjectCollection::DataPtr roleDataPtr;
			if (m_roleCollectionCompPtr->GetObjectData(roleId, roleDataPtr)){
				const IRole* rolePtr = dynamic_cast<const IRole*>(roleDataPtr.GetPtr());
				if (rolePtr != nullptr && rolePtr->GetProductId() == login.productId && rolePtr->IsDefault()){
					userPtr->AddRole(login.productId, roleId);
					break;
				}
			}
		}
	}

	if (m_userCollectionCompPtr->InsertNewObject("User", userName, QString(), userPtr.GetPtr(), userId).isEmpty()){
		SendErrorMessage(0, QStringLiteral("Unable to store the user registered with the %1 account '%2'").arg(provider.GetProviderName(), account.email));

		return CreateFailedResult(QStringLiteral("The user could not be created."));
	}

	SendInfoMessage(0, QStringLiteral("The user '%1' was registered with the %2 account").arg(account.email, provider.GetProviderName()));

	LoginResult result = LinkAccount(provider, userId, account);
	if (result.status == LS_LINKED){
		result.status = LS_SIGNED_IN;
	}

	return result;
}


bool CExternalLoginControllerComp::SynchronizeGroups(
			const IExternalOidcProvider& provider,
			const QByteArray& userId,
			const ExternalAccount& account,
			QString& errorMessage) const
{
	if (provider.GetGroupsClaim().isEmpty()){
		return true;
	}

	const IExternalOidcProvider::GroupMappings mappings = provider.GetGroupMappings();
	if (mappings.isEmpty()){
		return true;
	}

	if (!account.isGroupsClaimPresent){
		// No claim is not "no groups": e.g. Entra ID leaves the claim out for users with too many groups
		SendWarningMessage(0, QStringLiteral("The token of '%1' carries no '%2' claim, the groups of the user '%3' are kept")
					.arg(ToText(provider.GetProviderId()), provider.GetGroupsClaim(), ToText(userId)));

		return true;
	}

	// The internal groups the mappings manage, and those the account is in now
	QSet<QByteArray> managedGroupIds;
	QSet<QByteArray> grantedGroupIds;
	for (const QPair<QString, QByteArray>& mapping : mappings){
		managedGroupIds.insert(mapping.second);
		if (account.groups.contains(mapping.first)){
			grantedGroupIds.insert(mapping.second);
		}
	}

	if (m_groupCollectionCompPtr.IsValid()){
		for (auto groupIter = grantedGroupIds.begin(); groupIter != grantedGroupIds.end();){
			imtbase::IObjectCollection::DataPtr groupDataPtr;
			if (!m_groupCollectionCompPtr->GetObjectData(*groupIter, groupDataPtr)){
				SendWarningMessage(0, QStringLiteral("The group '%1' of the mapping of '%2' does not exist").arg(ToText(*groupIter), ToText(provider.GetProviderId())));
				groupIter = grantedGroupIds.erase(groupIter);
			}
			else{
				++groupIter;
			}
		}
	}

	imtbase::IObjectCollection::DataPtr userDataPtr;
	if (!m_userCollectionCompPtr->GetObjectData(userId, userDataPtr) || !userDataPtr.IsValid()){
		errorMessage = QStringLiteral("The user cannot be read");

		return false;
	}

	istd::IChangeableUniquePtr userCopyPtr = userDataPtr->CloneMe();
	IUserInfo* userInfoPtr = dynamic_cast<IUserInfo*>(userCopyPtr.GetPtr());
	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("The user cannot be read");

		return false;
	}

	const QByteArrayList currentGroupIds = userInfoPtr->GetGroups();

	bool isChanged = false;
	for (const QByteArray& groupId : managedGroupIds){
		const bool isMember = currentGroupIds.contains(groupId);
		const bool isGranted = grantedGroupIds.contains(groupId);
		if (isMember && !isGranted){
			userInfoPtr->RemoveFromGroup(groupId);
			isChanged = true;
		}
		else if (!isMember && isGranted){
			userInfoPtr->AddToGroup(groupId);
			isChanged = true;
		}
	}

	if (!isChanged){
		return true;
	}

	if (!m_userCollectionCompPtr->SetObjectData(userId, *userInfoPtr)){
		errorMessage = QStringLiteral("The user cannot be written");

		return false;
	}

	SendInfoMessage(0, QStringLiteral("The groups of the user '%1' were taken over from '%2'").arg(ToText(userId), ToText(provider.GetProviderId())));

	return true;
}


bool CExternalLoginControllerComp::SynchronizeProviderAccounts(
			const IExternalOidcProvider& provider,
			const IExternalDirectory& directory,
			AccountSyncResult& result) const
{
	const QByteArray providerId = provider.GetProviderId();

	bool isComplete = true;
	const IExternalIdentityManager::Identities identities = m_identityManagerCompPtr->GetProviderIdentities(providerId, &isComplete);
	if (!isComplete){
		SendWarningMessage(0, QStringLiteral("Not every account linked with '%1' could be read, the others are compared with the directory").arg(ToText(providerId)));
	}

	struct Answer
	{
		IExternalIdentitySharedPtr identityPtr;
		IExternalDirectory::AccountState state = IExternalDirectory::AS_UNKNOWN;
	};

	QList<Answer> answers;
	int goneCount = 0;
	int unknownCount = 0;
	QString lastError;
	for (const IExternalIdentitySharedPtr& identityPtr : identities){
		QString errorMessage;
		const IExternalDirectory::AccountState state = directory.ReadAccountState(provider, identityPtr->GetSubject(), errorMessage);
		if (state == IExternalDirectory::AS_UNKNOWN){
			++unknownCount;
			lastError = errorMessage;

			continue;
		}

		if (state == IExternalDirectory::AS_DISABLED || state == IExternalDirectory::AS_DELETED){
			++goneCount;
		}

		Answer answer;
		answer.identityPtr = identityPtr;
		answer.state = state;
		answers.append(answer);
	}

	result.checkedCount += answers.count();
	result.unknownCount += unknownCount;

	if (unknownCount > 0){
		SendWarningMessage(0, QStringLiteral("The directory could not answer for %1 account(s) of '%2', they are kept as they are: %3")
					.arg(unknownCount).arg(ToText(providerId), lastError));
	}

	if (goneCount > s_syncGuardMinCount && goneCount * 2 > answers.count()){
		SendErrorMessage(0, QStringLiteral("The directory reports %1 of %2 accounts of '%3' as disabled or deleted. No user is changed: please check the configuration of the directory.")
					.arg(goneCount).arg(answers.count()).arg(ToText(providerId)));

		return false;
	}

	for (const Answer& answer : std::as_const(answers)){
		const QByteArray userId = answer.identityPtr->GetUserId();
		const QByteArray markId = s_syncDisabledPrefix + ToHash(providerId + '\n' + userId);

		IUserInfoSharedPtr userPtr = GetUser(userId);
		if (!userPtr.IsValid()){
			continue;
		}

		if (answer.state == IExternalDirectory::AS_ENABLED){
			// Only a user this comparison disabled is enabled again, not one an administrator disabled
			CExternalLoginRecord markRecord;
			if (!m_recordStore.Get(markId, markRecord) || markRecord.GetKind() != s_syncDisabledKind){
				continue;
			}

			if (!userPtr->IsEnabled()){
				if (!SetUserEnabled(userId, true)){
					SendErrorMessage(0, QStringLiteral("The user '%1' cannot be enabled again").arg(ToText(userId)));
					isComplete = false;

					continue;
				}

				++result.enabledCount;
				SendInfoMessage(0, QStringLiteral("The user '%1' was enabled again: the '%2' account is enabled in the directory").arg(ToText(userId), ToText(providerId)));
			}

			m_recordStore.Remove(markId);

			continue;
		}

		if (IsSuperuser(userId, *userPtr)){
			SendWarningMessage(0, QStringLiteral("The '%1' account of the superuser is disabled or deleted in the directory, the superuser stays enabled").arg(ToText(providerId)));

			continue;
		}

		if (!userPtr->IsEnabled()){
			continue;
		}

		if (!SetUserEnabled(userId, false)){
			SendErrorMessage(0, QStringLiteral("The user '%1' cannot be disabled").arg(ToText(userId)));
			isComplete = false;

			continue;
		}

		++result.disabledCount;
		SendInfoMessage(0, QStringLiteral("The user '%1' was disabled: the '%2' account is %3 in the directory")
					.arg(ToText(userId), ToText(providerId), answer.state == IExternalDirectory::AS_DELETED ? QStringLiteral("deleted") : QStringLiteral("disabled")));

		CExternalLoginRecord markRecord;
		markRecord.SetId(markId);
		markRecord.SetKind(s_syncDisabledKind);
		markRecord.SetLookupKey(providerId);
		markRecord.SetExpiresAt(QDateTime::currentDateTimeUtc().addDays(s_syncMarkDays));
		markRecord.SetData(userId);
		if (!m_recordStore.Insert(markRecord) && !m_recordStore.Update(markRecord)){
			SendWarningMessage(0, QStringLiteral("The user '%1' will not be enabled again by the comparison with the directory").arg(ToText(userId)));
		}

		// A disabled user keeps no session: neither in the session collection nor for the sign-out at the provider
		if (m_sessionCollectionCompPtr.IsValid() && !UserSessions::RemoveUserSessions(*m_sessionCollectionCompPtr, userId)){
			SendErrorMessage(0, QStringLiteral("The sessions of the disabled user '%1' cannot be closed").arg(ToText(userId)));
			isComplete = false;
		}

		bool isRead = true;
		const CExternalLoginRecordStore::Records sessionRecords = m_recordStore.FindByLookupKey(
					s_sessionKind, GetSessionLookupKey(providerId, answer.identityPtr->GetSubject()), &isRead);
		for (const CExternalLoginRecord& sessionRecord : sessionRecords){
			m_recordStore.Remove(sessionRecord.GetId());
			ForgetSession(sessionRecord.GetId());
		}
	}

	return isComplete;
}


bool CExternalLoginControllerComp::SetUserEnabled(const QByteArray& userId, bool isEnabled) const
{
	imtbase::IObjectCollection::DataPtr userDataPtr;
	if (!m_userCollectionCompPtr->GetObjectData(userId, userDataPtr) || !userDataPtr.IsValid()){
		return false;
	}

	istd::IChangeableUniquePtr userCopyPtr = userDataPtr->CloneMe();
	IUserInfo* userInfoPtr = dynamic_cast<IUserInfo*>(userCopyPtr.GetPtr());
	if (userInfoPtr == nullptr){
		return false;
	}

	userInfoPtr->SetEnabled(isEnabled);

	return m_userCollectionCompPtr->SetObjectData(userId, *userInfoPtr);
}


IUserInfoSharedPtr CExternalLoginControllerComp::GetUser(const QByteArray& userId) const
{
	if (userId.isEmpty()){
		return IUserInfoSharedPtr();
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_userCollectionCompPtr->GetObjectData(userId, dataPtr)){
		return IUserInfoSharedPtr();
	}

	return dataPtr.dynamicCast<IUserInfo>();
}


bool CExternalLoginControllerComp::IsLoginUsed(const QByteArray& login) const
{
	// Unique without regard to case (IEC 62443-4-2 CR 1.4); users that cannot be read count as using it
	bool isRead = true;
	const QByteArrayList userIds = UserIdentifiers::FindUsersByLogin(*m_userCollectionCompPtr, login, &isRead);

	return !isRead || !userIds.isEmpty();
}


void CExternalLoginControllerComp::RemoveExpiredRecords() const
{
	const QDateTime now = QDateTime::currentDateTimeUtc();
	{
		// At most once a minute: expired records are never returned, the cleanup only frees their space
		QMutexLocker locker(&m_cacheMutex);
		if (m_lastCleanup.isValid() && m_lastCleanup.addSecs(s_cleanupIntervalSecs) > now){
			return;
		}

		m_lastCleanup = now;
	}

	m_recordStore.RemoveExpired(s_loginKind);
	m_recordStore.RemoveExpired(s_sessionKind);
	m_recordStore.RemoveExpired(s_providerSessionKind);
	m_recordStore.RemoveExpired(s_logoutTokenKind);
	m_recordStore.RemoveExpired(s_browserSessionKind);
	m_recordStore.RemoveExpired(s_syncDisabledKind);
}


bool CExternalLoginControllerComp::StoreLogin(const QByteArray& loginId, const PendingLogin& login, bool isNew) const
{
	CExternalLoginRecord record;
	record.SetId(GetLoginRecordId(loginId));
	record.SetKind(s_loginKind);
	record.SetLookupKey(login.state.isEmpty() ? QByteArray() : GetStateLookupKey(login.state));
	record.SetExpiresAt(login.expiresAt);
	record.SetData(SerializeLogin(login));

	return isNew ? m_recordStore.Insert(record) : m_recordStore.Update(record);
}


bool CExternalLoginControllerComp::ReadLogin(const QByteArray& loginId, PendingLogin& login) const
{
	if (loginId.isEmpty()){
		return false;
	}

	CExternalLoginRecord record;
	if (!m_recordStore.Get(GetLoginRecordId(loginId), record) || record.GetKind() != s_loginKind){
		return false;
	}

	return DeserializeLogin(record.GetData(), login);
}


QByteArray CExternalLoginControllerComp::GetLoginRecordId(const QByteArray& loginId)
{
	// The login ID is the client's secret: the store, possibly a database, knows only its hash
	return QByteArrayLiteral("login:") + ToHash(loginId);
}


QByteArray CExternalLoginControllerComp::GetStateLookupKey(const QByteArray& state)
{
	return ToHash(state);
}


QByteArray CExternalLoginControllerComp::SerializeLogin(const PendingLogin& login)
{
	QJsonObject result;
	result.insert(QStringLiteral("status"), int(login.result.status));
	result.insert(QStringLiteral("userId"), ToText(login.result.userId));
	result.insert(QStringLiteral("productId"), ToText(login.result.productId));
	result.insert(QStringLiteral("message"), login.result.message);
	result.insert(QStringLiteral("providerId"), ToText(login.result.providerId));
	result.insert(QStringLiteral("multiFactor"), login.result.isMultiFactorAuthenticated);
	result.insert(QStringLiteral("secondFactorAttempts"), login.result.secondFactorAttempts);
	result.insert(QStringLiteral("subject"), login.result.subject);
	result.insert(QStringLiteral("providerSessionId"), login.result.providerSessionId);
	result.insert(QStringLiteral("idToken"), login.result.idToken);
	result.insert(QStringLiteral("browserKeyHash"), QString::fromLatin1(login.result.browserKeyHash));

	QJsonObject data;
	data.insert(QStringLiteral("providerId"), ToText(login.providerId));
	data.insert(QStringLiteral("callbackUrl"), login.callbackUrl);
	data.insert(QStringLiteral("state"), QString::fromLatin1(login.state));
	data.insert(QStringLiteral("nonce"), QString::fromLatin1(login.nonce));
	data.insert(QStringLiteral("codeVerifier"), QString::fromLatin1(login.codeVerifier));
	data.insert(QStringLiteral("productId"), ToText(login.productId));
	data.insert(QStringLiteral("linkUserId"), ToText(login.linkUserId));
	data.insert(QStringLiteral("expiresAt"), login.expiresAt.toUTC().toString(Qt::ISODateWithMs));
	data.insert(QStringLiteral("result"), result);

	return QJsonDocument(data).toJson(QJsonDocument::Compact);
}


bool CExternalLoginControllerComp::DeserializeLogin(const QByteArray& data, PendingLogin& login)
{
	const QJsonDocument document = QJsonDocument::fromJson(data);
	if (!document.isObject()){
		return false;
	}

	const QJsonObject object = document.object();
	const QJsonObject result = object.value(QStringLiteral("result")).toObject();

	login = PendingLogin();
	login.providerId = object.value(QStringLiteral("providerId")).toString().toUtf8();
	login.callbackUrl = object.value(QStringLiteral("callbackUrl")).toString();
	login.state = object.value(QStringLiteral("state")).toString().toLatin1();
	login.nonce = object.value(QStringLiteral("nonce")).toString().toLatin1();
	login.codeVerifier = object.value(QStringLiteral("codeVerifier")).toString().toLatin1();
	login.productId = object.value(QStringLiteral("productId")).toString().toUtf8();
	login.linkUserId = object.value(QStringLiteral("linkUserId")).toString().toUtf8();
	login.expiresAt = QDateTime::fromString(object.value(QStringLiteral("expiresAt")).toString(), Qt::ISODateWithMs);

	const int status = result.value(QStringLiteral("status")).toInt(LS_UNKNOWN);
	if (status < LS_UNKNOWN || status > LS_FAILED){
		return false;
	}

	login.result.status = LoginStatus(status);
	login.result.userId = result.value(QStringLiteral("userId")).toString().toUtf8();
	login.result.productId = result.value(QStringLiteral("productId")).toString().toUtf8();
	login.result.message = result.value(QStringLiteral("message")).toString();
	login.result.providerId = result.value(QStringLiteral("providerId")).toString().toUtf8();
	login.result.isMultiFactorAuthenticated = result.value(QStringLiteral("multiFactor")).toBool();
	login.result.secondFactorAttempts = result.value(QStringLiteral("secondFactorAttempts")).toInt();
	login.result.subject = result.value(QStringLiteral("subject")).toString();
	login.result.providerSessionId = result.value(QStringLiteral("providerSessionId")).toString();
	login.result.idToken = result.value(QStringLiteral("idToken")).toString();
	login.result.browserKeyHash = result.value(QStringLiteral("browserKeyHash")).toString().toLatin1();

	return true;
}


QByteArray CExternalLoginControllerComp::GetSessionLookupKey(const QByteArray& providerId, const QString& subject)
{
	return ToHash(providerId + "\nsub\n" + subject.toUtf8());
}


QByteArray CExternalLoginControllerComp::GetProviderSessionLookupKey(const QByteArray& providerId, const QString& providerSessionId)
{
	return ToHash(providerId + "\nsid\n" + providerSessionId.toUtf8());
}


QByteArray CExternalLoginControllerComp::GetBrowserLookupKey(const QByteArray& browserKeyHash)
{
	return ToHash("browser\n" + browserKeyHash);
}


QString CExternalLoginControllerComp::ReadSubject(const IExternalOidcProvider& provider, const QJsonObject& claims)
{
	static const QRegularExpression s_separators(QStringLiteral("\\s+"));

	QStringList values;
	const QStringList claimNames = provider.GetSubjectClaim().split(s_separators, Qt::SkipEmptyParts);
	for (const QString& claimName : claimNames){
		const QString value = claims.value(claimName).toVariant().toString();
		if (value.isEmpty()){
			return QString();
		}

		values.append(value);
	}

	return values.join(QLatin1Char('/'));
}


bool CExternalLoginControllerComp::IsIssuerAccepted(const IExternalOidcProvider& provider, const QString& issuer, const QString& tenantId)
{
	if (issuer.isEmpty()){
		return false;
	}

	const QStringList issuers = provider.GetIssuers();
	for (const QString& acceptedIssuer : issuers){
		if (acceptedIssuer.contains(s_tenantPlaceholder)){
			// Only a tenant of the provider completes the issuer: without the list no token of several tenants is accepted
			if (!tenantId.isEmpty() && !provider.GetTenantIds().isEmpty() && IsTenantAccepted(provider, tenantId)){
				QString expectedIssuer = acceptedIssuer;
				expectedIssuer.replace(s_tenantPlaceholder, tenantId);
				if (issuer == expectedIssuer){
					return true;
				}
			}
		}
		else if (issuer == acceptedIssuer){
			return true;
		}
	}

	return false;
}


bool CExternalLoginControllerComp::IsTenantAccepted(const IExternalOidcProvider& provider, const QString& tenantId)
{
	const QStringList tenantIds = provider.GetTenantIds();

	return tenantIds.isEmpty() || (!tenantId.isEmpty() && tenantIds.contains(tenantId, Qt::CaseInsensitive));
}


bool CExternalLoginControllerComp::IsClaimTrue(const QJsonValue& value)
{
	// Apple sends flags as strings
	return value.toBool() || value.toString() == QStringLiteral("true");
}


bool CExternalLoginControllerComp::IsMultiFactorAuthenticated(const IExternalOidcProvider& provider, const QJsonObject& claims)
{
	const QStringList contexts = provider.GetMultiFactorContexts();
	const QString context = claims.value(QStringLiteral("acr")).toString();
	if (!context.isEmpty() && contexts.contains(context)){
		return true;
	}

	QStringList methods;
	const QJsonArray methodValues = claims.value(QStringLiteral("amr")).toArray();
	for (const QJsonValue& methodValue : methodValues){
		methods.append(methodValue.toString());
	}

	const QStringList multiFactorMethods = provider.GetMultiFactorMethods();
	for (const QString& method : methods){
		if (multiFactorMethods.contains(method)){
			return true;
		}
	}

	// RFC 8176: methods of two different kinds (knowledge, possession, inherence) are two factors
	static const QStringList s_knowledgeMethods = {QStringLiteral("pwd"), QStringLiteral("pin"), QStringLiteral("kba")};
	static const QStringList s_possessionMethods = {
				QStringLiteral("otp"), QStringLiteral("hwk"), QStringLiteral("swk"), QStringLiteral("sc"),
				QStringLiteral("sms"), QStringLiteral("tel"), QStringLiteral("pop")};
	static const QStringList s_inherenceMethods = {
				QStringLiteral("fpt"), QStringLiteral("face"), QStringLiteral("iris"), QStringLiteral("retina"), QStringLiteral("vbm")};

	int kinds = 0;
	for (const QStringList* kindMethodsPtr : {&s_knowledgeMethods, &s_possessionMethods, &s_inherenceMethods}){
		for (const QString& method : methods){
			if (kindMethodsPtr->contains(method)){
				++kinds;

				break;
			}
		}
	}

	return kinds >= 2;
}


QStringList CExternalLoginControllerComp::ReadGroups(const QJsonValue& value)
{
	QStringList retVal;

	if (value.isArray()){
		for (const QJsonValue& item : value.toArray()){
			const QString group = item.toVariant().toString().trimmed();
			if (!group.isEmpty()){
				retVal.append(group);
			}
		}
	}
	else if (value.isString()){
		// Some providers send the groups as one text
		static const QRegularExpression s_separators(QStringLiteral("[,\\s]+"));
		retVal = value.toString().split(s_separators, Qt::SkipEmptyParts);
	}

	return retVal;
}


QString CExternalLoginControllerComp::GetEmailDomain(const QString& email)
{
	const QString trimmedEmail = email.trimmed();
	const int separator = trimmedEmail.lastIndexOf(QLatin1Char('@'));
	if (separator <= 0 || separator == trimmedEmail.size() - 1){
		return QString();
	}

	return trimmedEmail.mid(separator + 1).toLower();
}


bool CExternalLoginControllerComp::IsAllowedEndpoint(const QString& url)
{
	const QUrl parsedUrl(url);
	if (!parsedUrl.isValid() || parsedUrl.host().isEmpty()){
		return false;
	}

	// An endpoint from a discovery document needs TLS, except on the loopback address (development, tests)
	if (parsedUrl.scheme() == QStringLiteral("https")){
		return true;
	}

	const QHostAddress address(parsedUrl.host());

	return parsedUrl.scheme() == QStringLiteral("http") && (parsedUrl.host() == QStringLiteral("localhost") || address.isLoopback());
}


QByteArray CExternalLoginControllerComp::CreateRandomString()
{
	quint32 randomData[8];
	QRandomGenerator::system()->fillRange(randomData);

	return QByteArray(reinterpret_cast<const char*>(randomData), sizeof(randomData))
				.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}


IExternalLoginController::LoginResult CExternalLoginControllerComp::CreateFailedResult(const QString& message)
{
	LoginResult result;
	result.status = LS_FAILED;
	result.message = message;

	return result;
}


} // namespace imtauth


