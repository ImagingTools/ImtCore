// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/COAuthAuthorizationServer.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QMutexLocker>
#include <QtCore/QRandomGenerator>
#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtCore/QUuid>

// ImtCore includes
#include <imtauth/COAuthRecord.h>
#include <imtauth/ExternalHttp.h>
#include <imtcrypt/CJsonWebSignature.h>


namespace imtauth
{


namespace
{


const QString s_logCategory = QStringLiteral("OAuth");
const QByteArray s_refreshTokenPrefix = QByteArrayLiteral("imt_ort_");
const QByteArray s_clientSecretPrefix = QByteArrayLiteral("imt_ocs_");
const QByteArray s_grantDescriptionPrefix = QByteArrayLiteral("OAuth grant ");

constexpr const char* s_authMethodNone	= "none";
constexpr const char* s_authMethodPost	= "client_secret_post";
constexpr const char* s_authMethodBasic	= "client_secret_basic";
constexpr qsizetype s_maxNonceLength	= 512;
const QString s_openIdScope = QStringLiteral("openid");
const QString s_profileScope = QStringLiteral("profile");
const QString s_emailScope = QStringLiteral("email");


QString ToIsoString(const QDateTime& time)
{
	return time.toUTC().toString(Qt::ISODate);
}


QDateTime FromIsoString(const QJsonValue& value)
{
	// The stored times end with Z: they are read back as UTC
	return QDateTime::fromString(value.toString(), Qt::ISODate);
}


QByteArray CreateUuid()
{
	return QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
}


QStringList ToStringList(const QJsonValue& value)
{
	QStringList retVal;
	for (const QJsonValue& item: value.toArray()){
		retVal.append(item.toString());
	}

	return retVal;
}


QString GetOrigin(const QUrl& url)
{
	const QString scheme = url.scheme().toLower();
	QString host = url.host().toLower();
	if (host.contains(QLatin1Char(':'))){
		host = QLatin1Char('[') + host + QLatin1Char(']');
	}

	QString retVal = scheme + QStringLiteral("://") + host;
	if (url.port() != -1 && !(scheme == QStringLiteral("https") && url.port() == 443) &&
				!(scheme == QStringLiteral("http") && url.port() == 80)){
		retVal += QLatin1Char(':') + QString::number(url.port());
	}

	return retVal;
}


bool IsCanonicalUuid(const QByteArray& value)
{
	return QUuid::fromString(QString::fromLatin1(value)).toString(QUuid::WithoutBraces).toLatin1() == value;
}


// Value of the choice of an organization on the page; no organization ID is "-"
const QByteArray s_outsideChoice = QByteArrayLiteral("-");


QByteArray GetChoiceValue(const IOAuthUserAuthenticator::Organization& organization)
{
	return organization.tenantId.isEmpty() ? s_outsideChoice : organization.tenantId;
}


QString GetOrganizationLabel(const IOAuthUserAuthenticator::Organization& organization)
{
	return organization.tenantId.isEmpty() ? QStringLiteral("Outside of any organization") : organization.name;
}


// The confirming button comes first in every form, so Enter submits it; the row is reversed to show Deny on the left
const QString s_pageStyle = QStringLiteral(
			"<style>body{font-family:'Segoe UI',sans-serif;margin:0;display:flex;align-items:center;justify-content:center;min-height:100vh;background:#f5f5f5;color:#202020}"
			"main{width:100%;max-width:400px;padding:32px;background:#fff;border:1px solid #ddd;border-radius:8px;box-sizing:border-box}"
			"h1{font-size:20px;margin:0 0 12px}p{margin:0 0 12px;line-height:1.5}.error{color:#b00020}"
			"label{display:block;margin:12px 0 4px}input[type=text],input[type=password]{width:100%;padding:8px;box-sizing:border-box;border:1px solid #bbb;border-radius:4px}"
			"label.choice{display:flex;gap:8px;align-items:center;margin:8px 0}"
			".buttons{display:flex;flex-direction:row-reverse;gap:8px;margin-top:20px}button{flex:1;padding:10px;border-radius:4px;border:1px solid #888;background:#fff;cursor:pointer}"
			"button.allow{background:#1a5fb4;border-color:#1a5fb4;color:#fff}"
			".notice{max-height:200px;overflow:auto;white-space:pre-wrap;padding:8px;margin:12px 0 0;border:1px solid #bbb;border-radius:4px}"
			".accept{display:flex;gap:8px;align-items:flex-start}"
			".separator{text-align:center;color:#666;margin:16px 0 8px}button.provider{display:block;width:100%;margin-top:8px}"
			"a.provider{display:block;padding:10px;margin:12px 0;text-align:center;border:1px solid #1a5fb4;border-radius:4px;color:#1a5fb4;text-decoration:none}</style>");


} // anonymous namespace


const QByteArray COAuthAuthorizationServer::s_clientTypeId = QByteArrayLiteral("OAuthClient");
const QByteArray COAuthAuthorizationServer::s_grantTypeId = QByteArrayLiteral("OAuthGrant");


// public methods

COAuthAuthorizationServer::COAuthAuthorizationServer()
	:m_tokenManagerPtr(nullptr),
	m_clientCollectionPtr(nullptr),
	m_grantCollectionPtr(nullptr),
	m_authenticatorPtr(nullptr),
	m_clock([](){ return QDateTime::currentDateTimeUtc(); })
{
}


void COAuthAuthorizationServer::SetSettings(const Settings& settings)
{
	m_settings = settings;
	while (m_settings.issuerUrl.endsWith(QLatin1Char('/'))){
		m_settings.issuerUrl.chop(1);
	}

	if (!m_settings.endpointPath.isEmpty() && !m_settings.endpointPath.startsWith(QLatin1Char('/'))){
		m_settings.endpointPath.prepend(QLatin1Char('/'));
	}

	while (m_settings.endpointPath.endsWith(QLatin1Char('/'))){
		m_settings.endpointPath.chop(1);
	}

	m_signingPublicKey = QJsonObject();
	if (!m_settings.idTokenSigningKey.isEmpty()){
		const QJsonObject publicKey = imtcrypt::CJsonWebSignature::GetPublicKey(m_settings.idTokenSigningKey);
		const QString keyType = publicKey.value("kty").toString();
		const QString curve = publicKey.value("crv").toString();

		QString algorithm;
		if (keyType == QStringLiteral("RSA")){
			algorithm = QStringLiteral("RS256");
		}
		else if (keyType == QStringLiteral("EC") && curve == QStringLiteral("P-256")){
			algorithm = QStringLiteral("ES256");
		}
		else if (keyType == QStringLiteral("OKP") && curve == QStringLiteral("Ed25519")){
			algorithm = QStringLiteral("EdDSA");
		}

		// The key ID follows the key, so a client finds a changed key by its ID
		const QByteArray keyId = imtcrypt::CJsonWebSignature::GetKeyThumbprint(publicKey);

		// A key that cannot sign (an RSA key shorter than 2048 bits) is found now, not at every token exchange
		QString signError;
		if (!algorithm.isEmpty() && !keyId.isEmpty()){
			QJsonObject testHeader;
			testHeader["alg"] = algorithm;
			testHeader["typ"] = QStringLiteral("JWT");
			QJsonObject testClaims;
			testClaims["iss"] = m_settings.issuerUrl;
			if (imtcrypt::CJsonWebSignature::Sign(testHeader, testClaims, m_settings.idTokenSigningKey, &signError).isEmpty()){
				algorithm.clear();
			}
		}

		if (algorithm.isEmpty() || keyId.isEmpty()){
			SendErrorMessage(0, QStringLiteral("The signing key of the ID tokens cannot be used: an RSA key of at least 2048 bits, a P-256 or an Ed25519 key is needed. OpenID Connect is off%1")
						.arg(signError.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(signError)), s_logCategory);
		}
		else{
			m_signingPublicKey = publicKey;
			m_signingPublicKey["kid"] = QString::fromLatin1(keyId);
			m_signingPublicKey["alg"] = algorithm;
			m_signingPublicKey["use"] = QStringLiteral("sig");
		}
	}
}


const COAuthAuthorizationServer::Settings& COAuthAuthorizationServer::GetSettings() const
{
	return m_settings;
}


void COAuthAuthorizationServer::SetTokenManager(IPersonalAccessTokenManager* tokenManagerPtr)
{
	m_tokenManagerPtr = tokenManagerPtr;
}


void COAuthAuthorizationServer::SetClientCollection(imtbase::IObjectCollection* collectionPtr)
{
	m_clientCollectionPtr = collectionPtr;
}


void COAuthAuthorizationServer::SetGrantCollection(imtbase::IObjectCollection* collectionPtr)
{
	m_grantCollectionPtr = collectionPtr;
}


void COAuthAuthorizationServer::SetUserAuthenticator(const IOAuthUserAuthenticator* authenticatorPtr)
{
	m_authenticatorPtr = authenticatorPtr;
}


void COAuthAuthorizationServer::SetClock(const std::function<QDateTime()>& clock)
{
	m_clock = clock;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::HandleMetadata() const
{
	const QString endpointBase = m_settings.issuerUrl + m_settings.endpointPath;

	QJsonObject metadata;
	metadata["issuer"] = m_settings.issuerUrl;
	metadata["authorization_endpoint"] = endpointBase + QStringLiteral("/authorize");
	metadata["token_endpoint"] = endpointBase + QStringLiteral("/token");
	metadata["registration_endpoint"] = endpointBase + QStringLiteral("/register");
	metadata["revocation_endpoint"] = endpointBase + QStringLiteral("/revoke");
	metadata["response_types_supported"] = QJsonArray{QStringLiteral("code")};
	metadata["response_modes_supported"] = QJsonArray{QStringLiteral("query")};
	metadata["grant_types_supported"] = QJsonArray{QStringLiteral("authorization_code"), QStringLiteral("refresh_token")};
	metadata["code_challenge_methods_supported"] = QJsonArray{QStringLiteral("S256")};
	metadata["token_endpoint_auth_methods_supported"] = QJsonArray{QString::fromLatin1(s_authMethodNone), QString::fromLatin1(s_authMethodPost), QString::fromLatin1(s_authMethodBasic)};
	metadata["revocation_endpoint_auth_methods_supported"] = metadata["token_endpoint_auth_methods_supported"];
	metadata["authorization_response_iss_parameter_supported"] = true;

	if (IsOpenIdConnectEnabled()){
		metadata["jwks_uri"] = endpointBase + QStringLiteral("/jwks");
		metadata["userinfo_endpoint"] = endpointBase + QStringLiteral("/userinfo");
		metadata["scopes_supported"] = QJsonArray{s_openIdScope, s_profileScope, s_emailScope};
		metadata["subject_types_supported"] = QJsonArray{QStringLiteral("public")};
		metadata["id_token_signing_alg_values_supported"] = QJsonArray{m_signingPublicKey.value("alg")};
		metadata["claims_supported"] = QJsonArray{
					QStringLiteral("iss"), QStringLiteral("sub"), QStringLiteral("aud"), QStringLiteral("exp"), QStringLiteral("iat"),
					QStringLiteral("auth_time"), QStringLiteral("nonce"), QStringLiteral("name"), QStringLiteral("preferred_username"), QStringLiteral("email")};
	}

	return CreateJsonResponse(HS_OK, metadata);
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::HandleJwks() const
{
	if (!IsOpenIdConnectEnabled()){
		return CreateErrorResponse(HS_NOT_FOUND, QStringLiteral("not_found"), QStringLiteral("OpenID Connect is not offered."));
	}

	QJsonObject body;
	body["keys"] = QJsonArray{m_signingPublicKey};

	HttpResponse response = CreateJsonResponse(HS_OK, body);
	// Public data; clients keep it until a token names another key
	response.headers.insert("cache-control", "public, max-age=3600");
	response.headers.remove("pragma");

	return response;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::HandleUserInfo(const HttpRequest& request) const
{
	auto invalidToken = [](const QString& description)
	{
		HttpResponse response = CreateErrorResponse(HS_UNAUTHORIZED, QStringLiteral("invalid_token"), description);
		response.headers.insert("www-authenticate", "Bearer error=\"invalid_token\"");

		return response;
	};

	if (!IsOpenIdConnectEnabled()){
		return CreateErrorResponse(HS_NOT_FOUND, QStringLiteral("not_found"), QStringLiteral("OpenID Connect is not offered."));
	}

	if (request.method != "GET" && request.method != "POST"){
		return CreateErrorResponse(HS_METHOD_NOT_ALLOWED, QStringLiteral("invalid_request"), QStringLiteral("Use GET or POST."));
	}

	const QByteArray authorization = request.headers.value("authorization");
	if (!authorization.startsWith("Bearer ")){
		HttpResponse response = CreateErrorResponse(HS_UNAUTHORIZED, QStringLiteral("invalid_request"), QStringLiteral("An access token is needed."));
		response.headers.insert("www-authenticate", "Bearer");

		return response;
	}

	if (m_tokenManagerPtr == nullptr || m_grantCollectionPtr == nullptr){
		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The access token cannot be checked."));
	}

	const QByteArray accessToken = authorization.mid(7).trimmed();
	QByteArray userId;
	QByteArray tokenId;
	QByteArrayList permissions;
	bool isCheckFailed = false;
	if (!m_tokenManagerPtr->ValidateToken(accessToken, userId, tokenId, permissions, nullptr, nullptr, &isCheckFailed)){
		if (isCheckFailed){
			return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The access token could not be checked."));
		}

		return invalidToken(QStringLiteral("The access token is invalid or expired."));
	}

	// Only the access token of a grant has claims: other personal access tokens of the user are refused
	const IPersonalAccessTokenSharedPtr tokenPtr = m_tokenManagerPtr->GetToken(tokenId);
	const QByteArray description = tokenPtr ? tokenPtr->GetDescription().toUtf8() : QByteArray();
	if (!description.startsWith(s_grantDescriptionPrefix)){
		return invalidToken(QStringLiteral("The access token was not issued by this authorization server."));
	}

	QJsonObject grant;
	if (!ReadRecord(m_grantCollectionPtr, description.mid(s_grantDescriptionPrefix.size()), grant) || grant.value("revoked").toBool()
				|| grant.value("accessTokenId").toString().toUtf8() != tokenId || grant.value("userId").toString().toUtf8() != userId){
		return invalidToken(QStringLiteral("The access token is invalid or expired."));
	}

	const QStringList scopes = grant.value("scope").toString().split(QLatin1Char(' '), Qt::SkipEmptyParts);
	if (!scopes.contains(s_openIdScope)){
		HttpResponse response = CreateErrorResponse(HS_FORBIDDEN, QStringLiteral("insufficient_scope"), QStringLiteral("The access token was issued without the scope openid."));
		response.headers.insert("www-authenticate", "Bearer error=\"insufficient_scope\", scope=\"openid\"");

		return response;
	}

	QJsonObject claims;
	claims["sub"] = QString::fromUtf8(userId);
	AddUserClaims(claims, scopes, grant.value("login").toString(), grant.value("name").toString(), grant.value("email").toString());

	return CreateJsonResponse(HS_OK, claims);
}


bool COAuthAuthorizationServer::IsOpenIdConnectEnabled() const
{
	return !m_signingPublicKey.isEmpty();
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::HandleRegister(const HttpRequest& request)
{
	if (request.method != "POST"){
		return CreateErrorResponse(HS_METHOD_NOT_ALLOWED, QStringLiteral("invalid_request"), QStringLiteral("Use POST."));
	}

	if (request.body.size() > MAX_BODY_SIZE){
		return CreateErrorResponse(HS_PAYLOAD_TOO_LARGE, QStringLiteral("invalid_client_metadata"), QStringLiteral("The request is too large."));
	}

	if (m_clientCollectionPtr == nullptr){
		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("Clients cannot be registered."));
	}

	// A client registered with the token of an administrator may use any redirect URI
	bool isManual = false;
	const QByteArray authorization = request.headers.value("authorization");
	if (!authorization.isEmpty()){
		const QByteArray accessToken = authorization.startsWith("Bearer ") ? authorization.mid(7).trimmed() : QByteArray();
		if (accessToken.isEmpty() || m_authenticatorPtr == nullptr || !m_authenticatorPtr->CanManageClients(accessToken)){
			return CreateErrorResponse(HS_FORBIDDEN, QStringLiteral("access_denied"), QStringLiteral("The token may not register clients."));
		}

		isManual = true;
	}
	else if (!m_settings.isDynamicRegistrationEnabled){
		return CreateErrorResponse(HS_FORBIDDEN, QStringLiteral("access_denied"), QStringLiteral("Clients are registered by the administrator."));
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(request.body, &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isObject()){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_client_metadata"), QStringLiteral("The body must be a JSON object."));
	}

	const QJsonObject metadata = document.object();

	const QJsonArray redirectUris = metadata.value("redirect_uris").toArray();
	if (redirectUris.isEmpty() || redirectUris.size() > MAX_REDIRECT_URIS){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_redirect_uri"), QStringLiteral("Give 1 to %1 redirect URIs.").arg(int(MAX_REDIRECT_URIS)));
	}

	QJsonArray acceptedUris;
	for (const QJsonValue& value: redirectUris){
		if (!value.isString() || !IsRedirectUriAllowed(value.toString(), isManual)){
			return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_redirect_uri"), QStringLiteral("A redirect URI is not allowed: only loopback addresses and the allowed hosts (HTTPS) may be used."));
		}

		acceptedUris.append(value.toString());
	}

	for (const QJsonValue& value: metadata.value("grant_types").toArray()){
		if (value.toString() != QStringLiteral("authorization_code") && value.toString() != QStringLiteral("refresh_token")){
			return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_client_metadata"), QStringLiteral("Only the grant types authorization_code and refresh_token are supported."));
		}
	}

	for (const QJsonValue& value: metadata.value("response_types").toArray()){
		if (value.toString() != QStringLiteral("code")){
			return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_client_metadata"), QStringLiteral("Only the response type code is supported."));
		}
	}

	QString authMethod = metadata.value("token_endpoint_auth_method").toString();
	if (authMethod.isEmpty()){
		authMethod = isManual ? QString::fromLatin1(s_authMethodBasic) : QString::fromLatin1(s_authMethodNone);
	}

	if (authMethod != QLatin1String(s_authMethodNone) && authMethod != QLatin1String(s_authMethodPost) && authMethod != QLatin1String(s_authMethodBasic)){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_client_metadata"), QStringLiteral("The token endpoint authentication method is not supported."));
	}

	QString clientName = metadata.value("client_name").toString().simplified();
	if (clientName.isEmpty()){
		clientName = QStringLiteral("Unnamed application");
	}

	clientName = clientName.left(MAX_CLIENT_NAME_LENGTH);

	if (!isManual){
		QMutexLocker locker(&m_mutex);

		const QDateTime hourAgo = GetNow().addSecs(-3600);
		while (!m_registrationTimes.isEmpty() && m_registrationTimes.first() < hourAgo){
			m_registrationTimes.removeFirst();
		}

		if (m_registrationTimes.size() >= m_settings.maxRegistrationsPerHour){
			SendWarningMessage(0, QStringLiteral("Dynamic client registration refused: limit per hour reached"), s_logCategory);

			return CreateErrorResponse(HS_TOO_MANY_REQUESTS, QStringLiteral("temporarily_unavailable"), QStringLiteral("Too many registrations; try again later."));
		}

		m_registrationTimes.append(GetNow());
	}

	const QByteArray clientId = CreateUuid();
	QByteArray clientSecret;

	QJsonObject client;
	client["clientId"] = QString::fromUtf8(clientId);
	client["clientName"] = clientName;
	client["redirectUris"] = acceptedUris;
	client["authMethod"] = authMethod;
	client["registration"] = isManual ? QStringLiteral("manual") : QStringLiteral("dynamic");
	client["createdAt"] = ToIsoString(GetNow());
	if (authMethod != QLatin1String(s_authMethodNone)){
		clientSecret = s_clientSecretPrefix + CreateRandomString(43);
		client["secretHash"] = QString::fromLatin1(HashSecret(clientSecret));
	}

	if (!WriteRecord(m_clientCollectionPtr, s_clientTypeId, clientId, client, true)){
		SendErrorMessage(0, QStringLiteral("The OAuth client could not be stored"), s_logCategory);

		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The client could not be registered."));
	}

	SendInfoMessage(0, QStringLiteral("OAuth client %1 registered (%2)").arg(QString::fromUtf8(clientId), client["registration"].toString()), s_logCategory);

	QJsonObject response;
	response["client_id"] = QString::fromUtf8(clientId);
	response["client_id_issued_at"] = GetNow().toSecsSinceEpoch();
	response["client_name"] = clientName;
	response["redirect_uris"] = acceptedUris;
	response["grant_types"] = QJsonArray{QStringLiteral("authorization_code"), QStringLiteral("refresh_token")};
	response["response_types"] = QJsonArray{QStringLiteral("code")};
	response["token_endpoint_auth_method"] = authMethod;
	if (!clientSecret.isEmpty()){
		response["client_secret"] = QString::fromLatin1(clientSecret);
		response["client_secret_expires_at"] = 0;
	}

	return CreateJsonResponse(HS_CREATED, response);
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::HandleAuthorize(const HttpRequest& request)
{
	if (request.method == "POST"){
		return CompleteAuthorization(request);
	}

	if (request.method != "GET"){
		return CreatePageResponse(HS_METHOD_NOT_ALLOWED, QStringLiteral("Not supported"), QStringLiteral("Open this page from the application."));
	}

	// Without a known client and its redirect URI the error cannot be sent back: it is shown
	const QByteArray clientId = request.query.value("client_id");
	QJsonObject client;
	if (clientId.isEmpty() || !ReadRecord(m_clientCollectionPtr, clientId, client)){
		return CreatePageResponse(HS_BAD_REQUEST, QStringLiteral("Unknown application"), QStringLiteral("The application is not registered at this server. Connect it again."));
	}

	QString redirectUri = QString::fromUtf8(request.query.value("redirect_uri"));
	const QStringList registeredUris = ToStringList(client.value("redirectUris"));
	if (redirectUri.isEmpty() && registeredUris.size() == 1){
		redirectUri = registeredUris.first();
	}

	if (redirectUri.isEmpty() || !IsRedirectUriRegistered(client, redirectUri)){
		return CreatePageResponse(HS_BAD_REQUEST, QStringLiteral("Invalid request"), QStringLiteral("The return address of the application is not registered."));
	}

	const QByteArray state = request.query.value("state");
	auto redirectError = [this, &redirectUri, &state](const QString& error, const QString& description)
	{
		QMap<QString, QString> parameters;
		parameters.insert(QStringLiteral("error"), error);
		parameters.insert(QStringLiteral("error_description"), description);
		if (!state.isEmpty()){
			parameters.insert(QStringLiteral("state"), QString::fromUtf8(state));
		}

		return CreateRedirect(redirectUri, parameters);
	};

	if (request.query.value("response_type") != "code"){
		return redirectError(QStringLiteral("unsupported_response_type"), QStringLiteral("Only the response type code is supported."));
	}

	const QByteArray codeChallenge = request.query.value("code_challenge");
	static const QRegularExpression s_challengeExpression(QStringLiteral("^[A-Za-z0-9_-]{43}$"));
	if (request.query.value("code_challenge_method") != "S256" || !s_challengeExpression.match(QString::fromLatin1(codeChallenge)).hasMatch()){
		return redirectError(QStringLiteral("invalid_request"), QStringLiteral("PKCE with the method S256 is required."));
	}

	const QString resource = QString::fromUtf8(request.query.value("resource"));
	const QByteArray productId = FindResourceProduct(resource);
	if (productId.isEmpty()){
		return redirectError(QStringLiteral("invalid_target"), QStringLiteral("The resource is not served by this authorization server."));
	}

	const QStringList scopes = QString::fromUtf8(request.query.value("scope")).split(QLatin1Char(' '), Qt::SkipEmptyParts);
	const QByteArray nonce = request.query.value("nonce");
	if (nonce.size() > s_maxNonceLength){
		return redirectError(QStringLiteral("invalid_request"), QStringLiteral("The nonce is too long."));
	}

	// The page always asks the user: a sign-in without it is not possible (OpenID Connect Core 3.1.2.6)
	if (QString::fromUtf8(request.query.value("prompt")).split(QLatin1Char(' '), Qt::SkipEmptyParts).contains(QStringLiteral("none"))){
		return redirectError(QStringLiteral("login_required"), QStringLiteral("The user has to sign in."));
	}

	PendingRequest pending;
	pending.clientId = clientId;
	pending.clientName = client.value("clientName").toString();
	pending.redirectUri = redirectUri;
	pending.state = state;
	pending.codeChallenge = codeChallenge;
	// The default resource is named, so a token request that names it matches
	pending.resource = resource.isEmpty() ? m_settings.defaultResourceUrl : resource;
	pending.productId = productId;
	pending.expiresAt = GetNow().addSecs(m_settings.requestLifetime);
	pending.scopes = scopes;
	pending.nonce = nonce;

	const QByteArray requestId = CreateRandomString(32);
	{
		QMutexLocker locker(&m_mutex);

		RemoveExpiredEntries();
		if (m_pendingRequests.size() >= MAX_PENDING_REQUESTS){
			return CreatePageResponse(HS_TOO_MANY_REQUESTS, QStringLiteral("Try again later"), QStringLiteral("Too many sign-ins are open at the moment."));
		}

		m_pendingRequests.insert(requestId, pending);
	}

	return ShowAuthorizationPage(requestId, pending, QString());
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::HandleToken(const HttpRequest& request)
{
	if (request.method != "POST"){
		return CreateErrorResponse(HS_METHOD_NOT_ALLOWED, QStringLiteral("invalid_request"), QStringLiteral("Use POST."));
	}

	if (request.body.size() > MAX_BODY_SIZE){
		return CreateErrorResponse(HS_PAYLOAD_TOO_LARGE, QStringLiteral("invalid_request"), QStringLiteral("The request is too large."));
	}

	const QMap<QByteArray, QByteArray> params = ParseForm(request.body);

	QJsonObject client;
	const ClientAuthentication authentication = AuthenticateClient(request, params, client);
	if (authentication == CA_FAILED){
		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The client could not be checked."));
	}

	if (authentication != CA_OK){
		HttpResponse response = CreateErrorResponse(HS_UNAUTHORIZED, QStringLiteral("invalid_client"), QStringLiteral("Client authentication failed."));
		if (request.headers.value("authorization").startsWith("Basic ")){
			response.headers.insert("www-authenticate", "Basic realm=\"oauth\"");
		}

		return response;
	}

	const QByteArray grantType = params.value("grant_type");
	if (grantType == "authorization_code"){
		return ExchangeCode(params, client);
	}

	if (grantType == "refresh_token"){
		return RefreshGrant(params, client);
	}

	return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("unsupported_grant_type"), QStringLiteral("Only authorization_code and refresh_token are supported."));
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::HandleRevoke(const HttpRequest& request)
{
	if (request.method != "POST"){
		return CreateErrorResponse(HS_METHOD_NOT_ALLOWED, QStringLiteral("invalid_request"), QStringLiteral("Use POST."));
	}

	if (request.body.size() > MAX_BODY_SIZE){
		return CreateErrorResponse(HS_PAYLOAD_TOO_LARGE, QStringLiteral("invalid_request"), QStringLiteral("The request is too large."));
	}

	const QMap<QByteArray, QByteArray> params = ParseForm(request.body);

	QJsonObject client;
	const ClientAuthentication authentication = AuthenticateClient(request, params, client);
	if (authentication == CA_FAILED){
		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The client could not be checked."));
	}

	if (authentication != CA_OK){
		return CreateErrorResponse(HS_UNAUTHORIZED, QStringLiteral("invalid_client"), QStringLiteral("Client authentication failed."));
	}

	const QByteArray token = params.value("token");

	// The grant of a refresh token is named in it; the grant of an access token in the description of the token
	QByteArray grantId;
	if (token.startsWith(s_refreshTokenPrefix)){
		grantId = token.mid(s_refreshTokenPrefix.size()).split('.').value(0);
	}
	else if (!token.isEmpty() && m_tokenManagerPtr != nullptr){
		QByteArray userId;
		QByteArray tokenId;
		QByteArrayList scopes;
		if (m_tokenManagerPtr->ValidateToken(token, userId, tokenId, scopes)){
			const IPersonalAccessTokenSharedPtr tokenPtr = m_tokenManagerPtr->GetToken(tokenId);
			const QByteArray description = tokenPtr.IsValid() ? tokenPtr->GetDescription().toUtf8() : QByteArray();
			if (description.startsWith(s_grantDescriptionPrefix)){
				grantId = description.mid(s_grantDescriptionPrefix.size());
			}
		}
	}

	// An unknown or foreign token is answered like a revoked one (RFC 7009, section 2.2)
	if (!grantId.isEmpty()){
		QMutexLocker locker(&m_grantMutex);

		QJsonObject grant;
		if (ReadRecord(m_grantCollectionPtr, grantId, grant) && grant.value("clientId").toString() == client.value("clientId").toString() && !grant.value("revoked").toBool()){
			bool isTokenOfGrant = !token.startsWith(s_refreshTokenPrefix) || AreSecretsEqual(HashSecret(token), grant.value("refreshHash").toString().toLatin1());
			if (isTokenOfGrant && !RevokeGrant(grant, QStringLiteral("revoked by the client"))){
				return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The token could not be revoked."));
			}
		}
	}

	HttpResponse response;
	response.status = HS_OK;
	AddSecurityHeaders(response);

	return response;
}


QByteArray COAuthAuthorizationServer::FindResourceProduct(const QString& resource) const
{
	if (resource.isEmpty()){
		return m_settings.defaultProductId;
	}

	const QString normalized = NormalizeResourceUrl(resource);
	if (normalized.isEmpty()){
		return QByteArray();
	}

	if (!m_settings.defaultResourceUrl.isEmpty() && normalized == NormalizeResourceUrl(m_settings.defaultResourceUrl)){
		return m_settings.defaultProductId;
	}

	for (auto iterator = m_settings.resourceProducts.cbegin(); iterator != m_settings.resourceProducts.cend(); ++iterator){
		if (NormalizeResourceUrl(iterator.key()) == normalized){
			return iterator.value();
		}
	}

	return QByteArray();
}


QString COAuthAuthorizationServer::NormalizeResourceUrl(const QString& url)
{
	QUrl parsed(url.trimmed(), QUrl::StrictMode);
	if (!parsed.isValid() || parsed.isRelative() || parsed.host().isEmpty() || parsed.hasFragment()){
		return QString();
	}

	parsed.setScheme(parsed.scheme().toLower());
	parsed.setHost(parsed.host().toLower());

	QString path = parsed.path();
	while (path.endsWith(QLatin1Char('/'))){
		path.chop(1);
	}

	parsed.setPath(path);

	return parsed.toString();
}


bool COAuthAuthorizationServer::IsLoopbackRedirectUri(const QUrl& url)
{
	const QString host = url.host().toLower();
	const QString scheme = url.scheme().toLower();

	return (scheme == QStringLiteral("http") || scheme == QStringLiteral("https")) &&
				(host == QStringLiteral("localhost") || host == QStringLiteral("127.0.0.1") || host == QStringLiteral("::1"));
}


QByteArray COAuthAuthorizationServer::CreateCodeChallenge(const QByteArray& codeVerifier)
{
	return QCryptographicHash::hash(codeVerifier, QCryptographicHash::Sha256).toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}


QByteArray COAuthAuthorizationServer::HashSecret(const QByteArray& secret)
{
	return QCryptographicHash::hash(secret, QCryptographicHash::Sha256).toHex();
}


QMap<QByteArray, QByteArray> COAuthAuthorizationServer::ParseForm(const QByteArray& body)
{
	// application/x-www-form-urlencoded: '+' encodes a space
	QByteArray data = body;
	data.replace('+', ' ');

	QMap<QByteArray, QByteArray> retVal;
	const QUrlQuery query(QString::fromUtf8(data));
	const QList<QPair<QString, QString>> items = query.queryItems(QUrl::FullyDecoded);
	for (const QPair<QString, QString>& item: items){
		// A parameter given twice is ambiguous (RFC 6749, section 3.1): it is dropped
		if (retVal.contains(item.first.toUtf8())){
			retVal.insert(item.first.toUtf8(), QByteArray());

			continue;
		}

		retVal.insert(item.first.toUtf8(), item.second.toUtf8());
	}

	return retVal;
}


// protected methods

QDateTime COAuthAuthorizationServer::GetNow() const
{
	return m_clock();
}


bool COAuthAuthorizationServer::ReadRecord(imtbase::IObjectCollection* collectionPtr, const QByteArray& id, QJsonObject& data) const
{
	if (collectionPtr == nullptr || !IsCanonicalUuid(id)){
		return false;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!collectionPtr->GetObjectData(id, dataPtr)){
		return false;
	}

	const COAuthRecord* recordPtr = dynamic_cast<const COAuthRecord*>(dataPtr.GetPtr());
	if (recordPtr == nullptr){
		return false;
	}

	data = recordPtr->GetData();

	return !data.isEmpty();
}


bool COAuthAuthorizationServer::WriteRecord(imtbase::IObjectCollection* collectionPtr, const QByteArray& typeId, const QByteArray& id, const QJsonObject& data, bool isNew) const
{
	if (collectionPtr == nullptr){
		return false;
	}

	CIdentifiableOAuthRecord record;
	record.SetObjectUuid(id);
	record.SetData(data);

	if (isNew){
		return collectionPtr->InsertNewObject(typeId, QString::fromUtf8(id), QString(), &record, id) == id;
	}

	return collectionPtr->SetObjectData(id, record);
}


COAuthAuthorizationServer::ClientAuthentication COAuthAuthorizationServer::AuthenticateClient(
			const HttpRequest& request,
			const QMap<QByteArray, QByteArray>& params,
			QJsonObject& client) const
{
	QByteArray clientId = params.value("client_id");
	QByteArray clientSecret = params.value("client_secret");
	bool isBasic = false;

	const QByteArray authorization = request.headers.value("authorization");
	if (authorization.startsWith("Basic ")){
		const QByteArray decoded = QByteArray::fromBase64(authorization.mid(6).trimmed());
		const int separatorIndex = decoded.indexOf(':');
		if (separatorIndex < 0){
			return CA_INVALID;
		}

		const QByteArray basicClientId = QByteArray::fromPercentEncoding(decoded.left(separatorIndex));
		if (!clientId.isEmpty() && clientId != basicClientId){
			return CA_INVALID;
		}

		// One method per request (RFC 6749, section 2.3)
		if (!clientSecret.isEmpty()){
			return CA_INVALID;
		}

		clientId = basicClientId;
		clientSecret = QByteArray::fromPercentEncoding(decoded.mid(separatorIndex + 1));
		isBasic = true;
	}

	if (clientId.isEmpty() || m_clientCollectionPtr == nullptr){
		return m_clientCollectionPtr == nullptr ? CA_FAILED : CA_INVALID;
	}

	if (!ReadRecord(m_clientCollectionPtr, clientId, client)){
		return CA_INVALID;
	}

	const QString authMethod = client.value("authMethod").toString();
	if (authMethod == QLatin1String(s_authMethodNone)){
		// A public client proves itself with PKCE; a secret it sends is not one it has
		return (clientSecret.isEmpty() && !isBasic) ? CA_OK : CA_INVALID;
	}

	if (clientSecret.isEmpty()){
		return CA_INVALID;
	}

	if ((authMethod == QLatin1String(s_authMethodBasic)) != isBasic){
		return CA_INVALID;
	}

	return AreSecretsEqual(HashSecret(clientSecret), client.value("secretHash").toString().toLatin1()) ? CA_OK : CA_INVALID;
}


bool COAuthAuthorizationServer::IsRedirectUriRegistered(const QJsonObject& client, const QString& redirectUri) const
{
	const QUrl requested(redirectUri, QUrl::StrictMode);
	for (const QString& registered: ToStringList(client.value("redirectUris"))){
		if (registered == redirectUri){
			return true;
		}

		// A native application listens on a free port of the loopback address (RFC 8252, section 7.3)
		const QUrl registeredUrl(registered, QUrl::StrictMode);
		if (IsLoopbackRedirectUri(registeredUrl) && IsLoopbackRedirectUri(requested) &&
					registeredUrl.scheme() == requested.scheme() &&
					registeredUrl.host() == requested.host() &&
					registeredUrl.path() == requested.path() &&
					registeredUrl.query() == requested.query()){
			return true;
		}
	}

	return false;
}


bool COAuthAuthorizationServer::IsRedirectUriAllowed(const QString& redirectUri, bool isManual) const
{
	const QUrl url(redirectUri, QUrl::StrictMode);
	if (!url.isValid() || url.isRelative() || url.hasFragment() || !url.userInfo().isEmpty()){
		return false;
	}

	if (IsLoopbackRedirectUri(url)){
		return true;
	}

	const QString scheme = url.scheme().toLower();
	if (isManual){
		// The administrator may register HTTPS addresses and the schemes of native applications
		return scheme != QStringLiteral("http") && scheme != QStringLiteral("javascript") && scheme != QStringLiteral("data") && scheme != QStringLiteral("file");
	}

	if (scheme != QStringLiteral("https") || url.host().isEmpty()){
		return false;
	}

	const QString host = url.host().toLower();
	for (const QString& allowedHost: m_settings.allowedRedirectHosts){
		if (host == allowedHost.trimmed().toLower()){
			return true;
		}
	}

	return false;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::ShowAuthorizationPage(const QByteArray& requestId, const PendingRequest& pending, const QString& message) const
{
	const QString productName = m_settings.productNames.value(pending.productId, QString::fromUtf8(pending.productId));
	const QString redirectHost = QUrl(pending.redirectUri).host();

	const QString messageHtml = message.isEmpty() ? QString() : QStringLiteral("<p class=\"error\">%1</p>").arg(message.toHtmlEscaped());

	// System use notification (IEC 62443-4-2 CR 1.12), shown before the sign-in
	IOAuthUserAuthenticator::SystemUseNotification notification;
	if (m_authenticatorPtr != nullptr){
		m_authenticatorPtr->GetSystemUseNotification(notification);
	}

	QString notificationHtml;
	if (!notification.text.isEmpty()){
		notificationHtml = QStringLiteral("<div class=\"notice\">%1</div>").arg(notification.text.toHtmlEscaped());
		if (notification.isAcknowledgmentRequired){
			notificationHtml += QStringLiteral("<label class=\"accept\"><input type=\"checkbox\" name=\"accept_notice\" value=\"1\" required> I have read and accept the notice above</label>");
		}
	}

	// External providers: buttons of the same form, so the notice accepted above goes with them
	QString providersHtml;
	const QList<IOAuthUserAuthenticator::ExternalProvider> providers = (m_authenticatorPtr != nullptr)
				? m_authenticatorPtr->GetExternalProviders()
				: QList<IOAuthUserAuthenticator::ExternalProvider>();
	for (const IOAuthUserAuthenticator::ExternalProvider& provider : providers){
		const QString name = provider.name.isEmpty() ? QString::fromUtf8(provider.id) : provider.name;
		providersHtml += QStringLiteral("<button type=\"submit\" name=\"provider\" value=\"%1\" class=\"provider\" formnovalidate>Sign in with %2</button>")
					.arg(QString::fromUtf8(provider.id).toHtmlEscaped(), name.toHtmlEscaped());
	}

	if (!providersHtml.isEmpty()){
		providersHtml.prepend(QStringLiteral("<p class=\"separator\">or</p>"));
	}

	const QString page = QStringLiteral(
				"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>Sign in to %1</title>%6"
				"</head><body><main>"
				"<h1>Sign in to %1</h1>"
				"<p><b>%2</b> wants to use %1 with your account and your permissions.</p>"
				"<p>After you allow it, the access is sent to <b>%3</b>. Allow it only if you started the connection there.</p>"
				"%4"
				"<form method=\"post\" autocomplete=\"on\">"
				"<input type=\"hidden\" name=\"request_id\" value=\"%5\">"
				"%7"
				"<label for=\"login\">User name</label><input type=\"text\" id=\"login\" name=\"login\" autocomplete=\"username\" required>"
				"<label for=\"password\">Password</label><input type=\"password\" id=\"password\" name=\"password\" autocomplete=\"current-password\" required>"
				"<label for=\"code\">Code from your authenticator app, if two-factor authentication is on</label><input type=\"text\" id=\"code\" name=\"code\" autocomplete=\"one-time-code\" inputmode=\"numeric\">"
				"<div class=\"buttons\"><button type=\"submit\" name=\"action\" value=\"allow\" class=\"allow\">Allow</button>"
				"<button type=\"submit\" name=\"action\" value=\"deny\" formnovalidate>Deny</button></div>"
				"%8"
				"</form></main></body></html>")
				.arg(productName.toHtmlEscaped(),
					pending.clientName.toHtmlEscaped(),
					redirectHost.toHtmlEscaped(),
					messageHtml,
					QString::fromLatin1(requestId),
					s_pageStyle,
					notificationHtml,
					providersHtml);

	HttpResponse response;
	response.status = HS_OK;
	response.contentType = QByteArrayLiteral("text/html; charset=utf-8");
	response.body = page.toUtf8();
	AddSecurityHeaders(response, pending.redirectUri);

	return response;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::ShowExternalSignInPage(const QByteArray& requestId, const PendingRequest& pending, const QString& message) const
{
	const QString productName = m_settings.productNames.value(pending.productId, QString::fromUtf8(pending.productId));
	const QString messageHtml = message.isEmpty() ? QString() : QStringLiteral("<p class=\"error\">%1</p>").arg(message.toHtmlEscaped());

	// A link and not a redirect: this page stays open, the user continues here after the provider
	const QString page = QStringLiteral(
				"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>Sign in to %1</title>%2"
				"</head><body><main>"
				"<h1>Sign in to %1</h1>"
				"<p>Sign in with %3 in a new window, then come back here and continue.</p>"
				"%4"
				"<a class=\"provider\" href=\"%5\" target=\"_blank\" rel=\"noopener noreferrer\">Open %3</a>"
				"<form method=\"post\" autocomplete=\"off\">"
				"<input type=\"hidden\" name=\"request_id\" value=\"%6\">"
				"<label for=\"code\">Code from your authenticator app, if two-factor authentication is on</label><input type=\"text\" id=\"code\" name=\"code\" autocomplete=\"one-time-code\" inputmode=\"numeric\">"
				"<div class=\"buttons\"><button type=\"submit\" name=\"action\" value=\"external\" class=\"allow\">Continue</button>"
				"<button type=\"submit\" name=\"action\" value=\"deny\">Deny</button></div>"
				"</form></main></body></html>")
				.arg(productName.toHtmlEscaped(),
					s_pageStyle,
					pending.externalProviderName.toHtmlEscaped(),
					messageHtml,
					pending.externalAuthorizationUrl.toHtmlEscaped(),
					QString::fromLatin1(requestId));

	HttpResponse response;
	response.status = HS_OK;
	response.contentType = QByteArrayLiteral("text/html; charset=utf-8");
	response.body = page.toUtf8();
	AddSecurityHeaders(response, pending.redirectUri);

	return response;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::ShowOrganizationPage(const QByteArray& requestId, const PendingRequest& pending, const QString& message) const
{
	const QString productName = m_settings.productNames.value(pending.productId, QString::fromUtf8(pending.productId));
	const QString redirectHost = QUrl(pending.redirectUri).host();

	const QString messageHtml = message.isEmpty() ? QString() : QStringLiteral("<p class=\"error\">%1</p>").arg(message.toHtmlEscaped());

	// No choice is preselected: the user names the organization the access works in
	QString choicesHtml;
	for (const IOAuthUserAuthenticator::Organization& organization : pending.organizations){
		choicesHtml += QStringLiteral("<label class=\"choice\"><input type=\"radio\" name=\"organization\" value=\"%1\" required>%2</label>")
					.arg(QString::fromUtf8(GetChoiceValue(organization)).toHtmlEscaped(), GetOrganizationLabel(organization).toHtmlEscaped());
	}

	const QString page = QStringLiteral(
				"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>Sign in to %1</title>%6"
				"</head><body><main>"
				"<h1>Choose the organization</h1>"
				"<p><b>%2</b> gets access to %1 in one organization only, with your permissions there.</p>"
				"<p>After you allow it, the access is sent to <b>%3</b>.</p>"
				"%4"
				"<form method=\"post\">"
				"<input type=\"hidden\" name=\"request_id\" value=\"%5\">"
				"%7"
				"<div class=\"buttons\"><button type=\"submit\" name=\"action\" value=\"allow\" class=\"allow\">Allow</button>"
				"<button type=\"submit\" name=\"action\" value=\"deny\" formnovalidate>Deny</button></div>"
				"</form></main></body></html>")
				.arg(productName.toHtmlEscaped(),
					pending.clientName.toHtmlEscaped(),
					redirectHost.toHtmlEscaped(),
					messageHtml,
					QString::fromLatin1(requestId),
					s_pageStyle,
					choicesHtml);

	HttpResponse response;
	response.status = HS_OK;
	response.contentType = QByteArrayLiteral("text/html; charset=utf-8");
	response.body = page.toUtf8();
	AddSecurityHeaders(response, pending.redirectUri);

	return response;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::CompleteAuthorization(const HttpRequest& request)
{
	if (request.body.size() > MAX_BODY_SIZE){
		return CreatePageResponse(HS_PAYLOAD_TOO_LARGE, QStringLiteral("Invalid request"), QStringLiteral("The request is too large."));
	}

	// The form is posted by the page of this server only
	const QByteArray origin = request.headers.value("origin");
	if (!origin.isEmpty() && QString::fromUtf8(origin).toLower() != GetOrigin(QUrl(m_settings.issuerUrl))){
		return CreatePageResponse(HS_FORBIDDEN, QStringLiteral("Invalid request"), QStringLiteral("The form was not sent from this server."));
	}

	const QMap<QByteArray, QByteArray> params = ParseForm(request.body);
	const QByteArray requestId = params.value("request_id");

	PendingRequest pending;
	{
		QMutexLocker locker(&m_mutex);

		RemoveExpiredEntries();
		if (requestId.isEmpty() || !m_pendingRequests.contains(requestId)){
			return CreatePageResponse(HS_BAD_REQUEST, QStringLiteral("Sign-in expired"), QStringLiteral("The sign-in took too long or was already finished. Start the connection again in the application."));
		}

		pending = m_pendingRequests.value(requestId);
	}

	QMap<QString, QString> parameters;
	if (!pending.state.isEmpty()){
		parameters.insert(QStringLiteral("state"), QString::fromUtf8(pending.state));
	}

	const QByteArray action = params.value("action");
	const QByteArray providerId = params.value("provider");
	if (action != "allow" && action != "external" && providerId.isEmpty()){
		{
			QMutexLocker locker(&m_mutex);

			m_pendingRequests.remove(requestId);
		}

		parameters.insert(QStringLiteral("error"), QStringLiteral("access_denied"));
		parameters.insert(QStringLiteral("error_description"), QStringLiteral("The user denied the access."));

		return CreateRedirect(pending.redirectUri, parameters);
	}

	// The second step: the user signed in and chooses one of the organizations offered then
	if (!pending.userId.isEmpty()){
		const QByteArray choice = params.value("organization");
		for (const IOAuthUserAuthenticator::Organization& organization : std::as_const(pending.organizations)){
			if (!choice.isEmpty() && GetChoiceValue(organization) == choice){
				return IssueCode(requestId, pending, pending.userId, organization);
			}
		}

		return ShowOrganizationPage(requestId, pending, QStringLiteral("Choose the organization the access works in."));
	}

	if (!providerId.isEmpty()){
		return BeginExternalSignIn(requestId, pending, params);
	}

	if (action == "external"){
		return ContinueExternalSignIn(requestId, pending, params, ExternalHttp::ReadCookie(request.headers.value("cookie"), ExternalHttp::GetBrowserKeyCookieName()));
	}

	const QString login = QString::fromUtf8(params.value("login")).trimmed();
	const QString password = QString::fromUtf8(params.value("password"));
	if (login.isEmpty() || password.isEmpty()){
		return ShowAuthorizationPage(requestId, pending, QStringLiteral("Enter your user name and password."));
	}

	if (m_authenticatorPtr == nullptr){
		return CreatePageResponse(HS_INTERNAL_ERROR, QStringLiteral("Sign-in not available"), QStringLiteral("The server cannot sign in users at the moment."));
	}

	// The page requires the check box when the acknowledgment is required; the sign-in itself enforces it
	const bool isSystemUseNotificationAccepted = params.value("accept_notice") == "1";
	const QString secondFactorCode = QString::fromUtf8(params.value("code")).trimmed();

	const IOAuthUserAuthenticator::AuthenticationResult result = m_authenticatorPtr->Authenticate(
				login,
				password,
				secondFactorCode,
				pending.productId,
				isSystemUseNotificationAccepted);
	if (result.status == IOAuthUserAuthenticator::AS_SECOND_FACTOR_REQUIRED){
		// Not a failed attempt: the password was right, the user is asked for the code
		const QString message = result.message.isEmpty() ? QStringLiteral("Enter the code from your authenticator app.") : result.message;

		return ShowAuthorizationPage(requestId, pending, message);
	}

	if (result.status != IOAuthUserAuthenticator::AS_OK || result.userId.isEmpty()){
		// Only wrong credentials count: a failed check is not the fault of the user
		if (result.status == IOAuthUserAuthenticator::AS_REFUSED && CountFailedAttempt(requestId)){
			return CreatePageResponse(HS_FORBIDDEN, QStringLiteral("Sign-in failed"), QStringLiteral("Too many attempts. Start the connection again in the application."));
		}

		QString message = result.message;
		if (message.isEmpty()){
			message = (result.status == IOAuthUserAuthenticator::AS_REFUSED) ? QStringLiteral("The user name or the password is wrong.") : QStringLiteral("The sign-in could not be checked. Try again later.");
		}

		return ShowAuthorizationPage(requestId, pending, message);
	}

	return FinishSignIn(requestId, pending, result, login);
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::FinishSignIn(
			const QByteArray& requestId,
			PendingRequest pending,
			const IOAuthUserAuthenticator::AuthenticationResult& result,
			const QString& login)
{
	QMap<QString, QString> parameters;
	if (!pending.state.isEmpty()){
		parameters.insert(QStringLiteral("state"), QString::fromUtf8(pending.state));
	}

	// Only where the user holds permissions in the product can the access work
	QList<IOAuthUserAuthenticator::Organization> organizations;
	for (const IOAuthUserAuthenticator::Organization& organization : result.organizations){
		if (!organization.permissions.isEmpty()){
			organizations.append(organization);
		}
	}

	if (organizations.isEmpty()){
		{
			QMutexLocker locker(&m_mutex);

			m_pendingRequests.remove(requestId);
		}

		parameters.insert(QStringLiteral("error"), QStringLiteral("access_denied"));
		parameters.insert(QStringLiteral("error_description"), QStringLiteral("The user has no permissions in the product."));

		return CreateRedirect(pending.redirectUri, parameters);
	}

	pending.authTime = GetNow();
	pending.login = result.login.isEmpty() ? login : result.login;
	pending.externalLoginId.clear();
	pending.name = result.name;
	pending.email = result.email;

	if (organizations.size() == 1){
		return IssueCode(requestId, pending, result.userId, organizations.first());
	}

	// Several places: the user chooses one; the request keeps the signed-in user meanwhile
	{
		QMutexLocker locker(&m_mutex);

		auto iterator = m_pendingRequests.find(requestId);
		if (iterator == m_pendingRequests.end()){
			return CreatePageResponse(HS_BAD_REQUEST, QStringLiteral("Sign-in expired"), QStringLiteral("The sign-in was already finished. Start the connection again in the application."));
		}

		iterator->userId = result.userId;
		iterator->organizations = organizations;
		iterator->authTime = pending.authTime;
		iterator->login = pending.login;
		iterator->name = pending.name;
		iterator->email = pending.email;
		iterator->externalLoginId.clear();
		pending = *iterator;
	}

	return ShowOrganizationPage(requestId, pending, QString());
}


bool COAuthAuthorizationServer::CountFailedAttempt(const QByteArray& requestId)
{
	QMutexLocker locker(&m_mutex);

	auto iterator = m_pendingRequests.find(requestId);
	if (iterator == m_pendingRequests.end()){
		return false;
	}

	if (++iterator->attemptCount < MAX_SIGN_IN_ATTEMPTS){
		return false;
	}

	m_pendingRequests.erase(iterator);

	return true;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::BeginExternalSignIn(
			const QByteArray& requestId,
			PendingRequest pending,
			const QMap<QByteArray, QByteArray>& params)
{
	if (m_authenticatorPtr == nullptr){
		return CreatePageResponse(HS_INTERNAL_ERROR, QStringLiteral("Sign-in not available"), QStringLiteral("The server cannot sign in users at the moment."));
	}

	// Only a provider the page offers
	const QByteArray providerId = params.value("provider");
	QString providerName;
	const QList<IOAuthUserAuthenticator::ExternalProvider> providers = m_authenticatorPtr->GetExternalProviders();
	for (const IOAuthUserAuthenticator::ExternalProvider& provider : providers){
		if (provider.id == providerId){
			providerName = provider.name.isEmpty() ? QString::fromUtf8(provider.id) : provider.name;
		}
	}

	if (providerName.isEmpty()){
		return ShowAuthorizationPage(requestId, pending, QStringLiteral("This sign-in is not offered."));
	}

	QByteArray loginId;
	QString authorizationUrl;
	QString message;
	if (!m_authenticatorPtr->BeginExternalSignIn(providerId, pending.productId, params.value("accept_notice") == "1", loginId, authorizationUrl, message)
				|| loginId.isEmpty()){
		return ShowAuthorizationPage(requestId, pending, message.isEmpty() ? QStringLiteral("The sign-in could not be started. Try again later.") : message);
	}

	// The page links the provider: only a web address
	const QUrl url(authorizationUrl, QUrl::StrictMode);
	const QString scheme = url.scheme().toLower();
	if (!url.isValid() || url.host().isEmpty() || (scheme != QStringLiteral("https") && scheme != QStringLiteral("http"))){
		return ShowAuthorizationPage(requestId, pending, QStringLiteral("The sign-in could not be started. Try again later."));
	}

	{
		QMutexLocker locker(&m_mutex);

		auto iterator = m_pendingRequests.find(requestId);
		if (iterator == m_pendingRequests.end()){
			return CreatePageResponse(HS_BAD_REQUEST, QStringLiteral("Sign-in expired"), QStringLiteral("The sign-in took too long or was already finished. Start the connection again in the application."));
		}

		// A new start replaces an earlier one: the earlier login can no longer be finished here
		iterator->externalLoginId = loginId;
		iterator->externalProviderName = providerName;
		iterator->externalAuthorizationUrl = authorizationUrl;
		pending = *iterator;
	}

	return ShowExternalSignInPage(requestId, pending, QString());
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::ContinueExternalSignIn(
			const QByteArray& requestId,
			PendingRequest pending,
			const QMap<QByteArray, QByteArray>& params,
			const QByteArray& browserKey)
{
	if (pending.externalLoginId.isEmpty()){
		return ShowAuthorizationPage(requestId, pending, QStringLiteral("Choose the account to sign in with."));
	}

	if (m_authenticatorPtr == nullptr){
		return CreatePageResponse(HS_INTERNAL_ERROR, QStringLiteral("Sign-in not available"), QStringLiteral("The server cannot sign in users at the moment."));
	}

	const QString secondFactorCode = QString::fromUtf8(params.value("code")).trimmed();
	const IOAuthUserAuthenticator::AuthenticationResult result = m_authenticatorPtr->CompleteExternalSignIn(pending.externalLoginId, secondFactorCode, pending.productId, browserKey);

	if (result.status == IOAuthUserAuthenticator::AS_PENDING){
		return ShowExternalSignInPage(requestId, pending, QStringLiteral("The sign-in at %1 is not finished yet. Finish it in the other window, then continue.").arg(pending.externalProviderName));
	}

	if (result.status == IOAuthUserAuthenticator::AS_SECOND_FACTOR_REQUIRED){
		// The login stays: the same login is finished with the code
		return ShowExternalSignInPage(requestId, pending, result.message.isEmpty() ? QStringLiteral("Enter the code from your authenticator app.") : result.message);
	}

	if (result.status == IOAuthUserAuthenticator::AS_OK && !result.userId.isEmpty()){
		return FinishSignIn(requestId, pending, result, QString());
	}

	// A finished login is given out once: a new attempt starts at the provider again
	{
		QMutexLocker locker(&m_mutex);

		auto iterator = m_pendingRequests.find(requestId);
		if (iterator != m_pendingRequests.end()){
			iterator->externalLoginId.clear();
			iterator->externalAuthorizationUrl.clear();
			pending = *iterator;
		}
	}

	if (result.status == IOAuthUserAuthenticator::AS_REFUSED && CountFailedAttempt(requestId)){
		return CreatePageResponse(HS_FORBIDDEN, QStringLiteral("Sign-in failed"), QStringLiteral("Too many attempts. Start the connection again in the application."));
	}

	QString message = result.message;
	if (message.isEmpty()){
		message = (result.status == IOAuthUserAuthenticator::AS_REFUSED) ? QStringLiteral("The sign-in was refused.") : QStringLiteral("The sign-in could not be checked. Try again later.");
	}

	return ShowAuthorizationPage(requestId, pending, message);
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::IssueCode(
			const QByteArray& requestId,
			const PendingRequest& pending,
			const QByteArray& userId,
			const IOAuthUserAuthenticator::Organization& organization)
{
	QMap<QString, QString> parameters;
	if (!pending.state.isEmpty()){
		parameters.insert(QStringLiteral("state"), QString::fromUtf8(pending.state));
	}

	IssuedCode issuedCode;
	issuedCode.clientId = pending.clientId;
	issuedCode.redirectUri = pending.redirectUri;
	issuedCode.codeChallenge = pending.codeChallenge;
	issuedCode.resource = pending.resource;
	issuedCode.productId = pending.productId;
	issuedCode.userId = userId;
	issuedCode.permissions = organization.permissions;
	issuedCode.tenantId = organization.tenantId;
	issuedCode.tenantName = organization.name;
	issuedCode.expiresAt = GetNow().addSecs(m_settings.codeLifetime);
	issuedCode.scopes = pending.scopes;
	issuedCode.nonce = pending.nonce;
	issuedCode.authTime = pending.authTime;
	issuedCode.login = pending.login;
	issuedCode.name = pending.name;
	issuedCode.email = pending.email;

	const QByteArray code = CreateRandomString(43);
	{
		QMutexLocker locker(&m_mutex);

		// A request gives one code: a second submit of the form finds it finished
		if (!m_pendingRequests.remove(requestId)){
			return CreatePageResponse(HS_BAD_REQUEST, QStringLiteral("Sign-in expired"), QStringLiteral("The sign-in was already finished. Start the connection again in the application."));
		}

		m_codes.insert(code, issuedCode);
	}

	parameters.insert(QStringLiteral("code"), QString::fromLatin1(code));

	return CreateRedirect(pending.redirectUri, parameters);
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::ExchangeCode(const QMap<QByteArray, QByteArray>& params, const QJsonObject& client)
{
	const QByteArray code = params.value("code");

	// The code is taken, used and marked as used under one lock: a second exchange at the same time finds it used
	QMutexLocker grantLocker(&m_grantMutex);

	IssuedCode issuedCode;
	QByteArray reusedGrantId;
	bool isFound = false;
	{
		QMutexLocker locker(&m_mutex);

		RemoveExpiredEntries();
		if (m_codes.contains(code)){
			issuedCode = m_codes.take(code);
			isFound = true;
		}
		else{
			// Kept until the code expires, so a failed ending is repeated on the next use
			reusedGrantId = m_usedCodes.value(code).first;
		}
	}

	if (!reusedGrantId.isEmpty()){
		// A code used twice may be stolen: the tokens issued with it end (RFC 6749, section 4.1.2)
		QJsonObject grant;
		if (ReadRecord(m_grantCollectionPtr, reusedGrantId, grant) && !grant.value("revoked").toBool()
					&& !RevokeGrant(grant, QStringLiteral("authorization code used twice"))){
			return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The grant of the authorization code could not be ended."));
		}
	}

	if (!isFound){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_grant"), QStringLiteral("The authorization code is invalid or expired."));
	}

	if (issuedCode.clientId.constData() != client.value("clientId").toString()){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_grant"), QStringLiteral("The authorization code was issued to another client."));
	}

	if (QString::fromUtf8(params.value("redirect_uri")) != issuedCode.redirectUri){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_grant"), QStringLiteral("The redirect URI differs from the one of the authorization request."));
	}

	const QByteArray codeVerifier = params.value("code_verifier");
	static const QRegularExpression s_verifierExpression(QStringLiteral("^[A-Za-z0-9._~-]{43,128}$"));
	if (!s_verifierExpression.match(QString::fromLatin1(codeVerifier)).hasMatch() || !AreSecretsEqual(CreateCodeChallenge(codeVerifier), issuedCode.codeChallenge)){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_grant"), QStringLiteral("The code verifier does not match."));
	}

	const QString resource = QString::fromUtf8(params.value("resource"));
	if (!resource.isEmpty() && NormalizeResourceUrl(resource) != NormalizeResourceUrl(issuedCode.resource)){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_target"), QStringLiteral("The resource differs from the one of the authorization request."));
	}

	// The client asked for an ID token: no tokens without it
	const QByteArray idToken = CreateIdToken(issuedCode.clientId, issuedCode);
	if (idToken.isEmpty() && IsOpenIdConnectEnabled() && issuedCode.scopes.contains(s_openIdScope)){
		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The ID token could not be issued."));
	}

	QJsonObject grant;
	grant["grantId"] = QString::fromUtf8(CreateUuid());
	grant["clientId"] = client.value("clientId");
	grant["clientName"] = client.value("clientName");
	grant["userId"] = QString::fromUtf8(issuedCode.userId);
	grant["productId"] = QString::fromUtf8(issuedCode.productId);
	grant["tenantId"] = QString::fromUtf8(issuedCode.tenantId);
	grant["tenantName"] = issuedCode.tenantName;
	grant["resource"] = issuedCode.resource;
	grant["createdAt"] = ToIsoString(GetNow());
	grant["maxExpiresAt"] = ToIsoString(GetNow().addSecs(m_settings.refreshTokenMaxLifetime));
	grant["revoked"] = false;
	// The claims of the sign-in, for the user info endpoint
	grant["scope"] = issuedCode.scopes.join(QLatin1Char(' '));
	grant["login"] = issuedCode.login;
	grant["name"] = issuedCode.name;
	grant["email"] = issuedCode.email;

	HttpResponse response = IssueTokens(client, grant, issuedCode.permissions, true, idToken);
	if (response.status == HS_OK){
		QMutexLocker codeLocker(&m_mutex);

		m_usedCodes.insert(code, qMakePair(grant.value("grantId").toString().toUtf8(), issuedCode.expiresAt));
	}

	return response;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::RefreshGrant(const QMap<QByteArray, QByteArray>& params, const QJsonObject& client)
{
	const QByteArray refreshToken = params.value("refresh_token");
	const QByteArray grantId = refreshToken.startsWith(s_refreshTokenPrefix) ? refreshToken.mid(s_refreshTokenPrefix.size()).split('.').value(0) : QByteArray();
	const HttpResponse invalidGrant = CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_grant"), QStringLiteral("The refresh token is invalid or expired."));

	QMutexLocker locker(&m_grantMutex);

	QJsonObject grant;
	if (grantId.isEmpty() || !ReadRecord(m_grantCollectionPtr, grantId, grant) || grant.value("revoked").toBool()){
		return invalidGrant;
	}

	if (grant.value("clientId").toString() != client.value("clientId").toString()){
		return invalidGrant;
	}

	const QByteArray tokenHash = HashSecret(refreshToken);
	if (!AreSecretsEqual(tokenHash, grant.value("refreshHash").toString().toLatin1())){
		// A token of an earlier rotation: someone else holds one of the tokens (RFC 9700, section 4.14.2)
		const QJsonArray usedRefreshHashes = grant.value("usedRefreshHashes").toArray();
		for (const QJsonValue& usedRefreshHash : usedRefreshHashes){
			if (!AreSecretsEqual(tokenHash, usedRefreshHash.toString().toLatin1())){
				continue;
			}

			SendWarningMessage(0, QStringLiteral("OAuth grant %1 ended: a rotated refresh token was used again").arg(QString::fromUtf8(grantId)), s_logCategory);
			if (!RevokeGrant(grant, QStringLiteral("rotated refresh token used again"))){
				return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The grant could not be ended."));
			}

			break;
		}

		return invalidGrant;
	}

	const QDateTime now = GetNow();
	if (FromIsoString(grant.value("expiresAt")) <= now || FromIsoString(grant.value("maxExpiresAt")) <= now){
		return invalidGrant;
	}

	const QString resource = QString::fromUtf8(params.value("resource"));
	if (!resource.isEmpty() && NormalizeResourceUrl(resource) != NormalizeResourceUrl(grant.value("resource").toString())){
		return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_target"), QStringLiteral("The resource differs from the one of the grant."));
	}

	if (grant.value("usedRefreshHashes").toArray().size() >= MAX_REFRESH_TOKEN_ROTATIONS){
		SendWarningMessage(0, QStringLiteral("OAuth grant %1 ended: refresh token rotation limit reached").arg(QString::fromUtf8(grantId)), s_logCategory);
		if (!RevokeGrant(grant, QStringLiteral("refresh token rotation limit reached"))){
			return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The grant could not be ended."));
		}

		return invalidGrant;
	}

	// The user ends a grant by revoking its access token; the permissions of the new token are those of the grant
	if (m_tokenManagerPtr == nullptr){
		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("Tokens cannot be issued."));
	}

	const IPersonalAccessTokenSharedPtr accessTokenPtr = m_tokenManagerPtr->GetToken(grant.value("accessTokenId").toString().toUtf8());
	if (!accessTokenPtr.IsValid()){
		// Removed by the user, or not readable: no new token, but nothing is ended on a failed read
		return invalidGrant;
	}

	if (accessTokenPtr->IsRevoked()){
		if (!RevokeGrant(grant, QStringLiteral("access token revoked by the user"))){
			return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The grant could not be ended."));
		}

		return invalidGrant;
	}

	// The organization of a grant never changes: a token of another one is not of this grant
	if (accessTokenPtr->GetTenantId() != grant.value("tenantId").toString().toUtf8()){
		SendErrorMessage(0, QStringLiteral("OAuth grant %1: the access token is of another organization").arg(QString::fromUtf8(grantId)), s_logCategory);

		return invalidGrant;
	}

	return IssueTokens(client, grant, accessTokenPtr->GetScopes(), false);
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::IssueTokens(const QJsonObject& client, QJsonObject grant, const QByteArrayList& permissions, bool isNewGrant, const QByteArray& idToken)
{
	if (m_tokenManagerPtr == nullptr || m_grantCollectionPtr == nullptr){
		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("Tokens cannot be issued."));
	}

	const QDateTime now = GetNow();
	const QByteArray grantId = grant.value("grantId").toString().toUtf8();
	const QDateTime accessExpiresAt = now.addSecs(m_settings.accessTokenLifetime);

	// The user tells the tokens of the organizations apart by their names
	const QString tenantName = grant.value("tenantName").toString();
	const QString tokenName = tenantName.isEmpty()
				? QStringLiteral("OAuth: %1").arg(client.value("clientName").toString())
				: QStringLiteral("OAuth: %1 (%2)").arg(client.value("clientName").toString(), tenantName);
	const IPersonalAccessTokenManager::TokenCreationResult accessToken = m_tokenManagerPtr->CreateToken(
				grant.value("userId").toString().toUtf8(),
				grant.value("productId").toString().toUtf8(),
				tokenName,
				QString::fromUtf8(s_grantDescriptionPrefix + grantId),
				permissions,
				accessExpiresAt,
				QByteArray(),
				grant.value("tenantId").toString().toUtf8());
	if (!accessToken.success || accessToken.rawToken.isEmpty()){
		SendErrorMessage(0, QStringLiteral("The access token of OAuth grant %1 could not be created").arg(QString::fromUtf8(grantId)), s_logCategory);

		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The access token could not be issued."));
	}

	// The token before the rotation ends with it, in one step with the check that the user did not revoke it
	const QByteArray previousAccessTokenId = grant.value("accessTokenId").toString().toUtf8();
	if (!isNewGrant && !previousAccessTokenId.isEmpty()){
		const IPersonalAccessTokenManager::DeletionResult deletion = m_tokenManagerPtr->DeleteActiveToken(previousAccessTokenId);
		if (deletion != IPersonalAccessTokenManager::DR_DELETED){
			m_tokenManagerPtr->DeleteToken(accessToken.tokenId);
		}

		if (deletion == IPersonalAccessTokenManager::DR_FAILED){
			SendErrorMessage(0, QStringLiteral("The previous access token of OAuth grant %1 could not be ended").arg(QString::fromUtf8(grantId)), s_logCategory);

			return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The tokens could not be issued."));
		}

		if (deletion != IPersonalAccessTokenManager::DR_DELETED){
			if (!RevokeGrant(grant, QStringLiteral("access token revoked by the user"))){
				return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The grant could not be ended."));
			}

			return CreateErrorResponse(HS_BAD_REQUEST, QStringLiteral("invalid_grant"), QStringLiteral("The refresh token is invalid or expired."));
		}
	}

	const QByteArray refreshToken = s_refreshTokenPrefix + grantId + '.' + CreateRandomString(43);

	QDateTime refreshExpiresAt = now.addSecs(m_settings.refreshTokenIdleLifetime);
	const QDateTime maxExpiresAt = FromIsoString(grant.value("maxExpiresAt"));
	if (maxExpiresAt.isValid() && maxExpiresAt < refreshExpiresAt){
		refreshExpiresAt = maxExpiresAt;
	}

	// Every rotated token stays known, so the use of any of them ends the grant
	if (!isNewGrant){
		QJsonArray usedRefreshHashes = grant.value("usedRefreshHashes").toArray();
		usedRefreshHashes.append(grant.value("refreshHash"));
		grant["usedRefreshHashes"] = usedRefreshHashes;
	}
	grant["refreshHash"] = QString::fromLatin1(HashSecret(refreshToken));
	grant["accessTokenId"] = QString::fromUtf8(accessToken.tokenId);
	grant["refreshedAt"] = ToIsoString(now);
	grant["expiresAt"] = ToIsoString(refreshExpiresAt);

	if (!WriteRecord(m_grantCollectionPtr, s_grantTypeId, grantId, grant, isNewGrant)){
		// A rotated grant keeps its ended token: it is not refreshed any more and fails closed
		m_tokenManagerPtr->DeleteToken(accessToken.tokenId);
		SendErrorMessage(0, QStringLiteral("OAuth grant %1 could not be stored").arg(QString::fromUtf8(grantId)), s_logCategory);

		return CreateErrorResponse(HS_INTERNAL_ERROR, QStringLiteral("server_error"), QStringLiteral("The tokens could not be issued."));
	}

	if (isNewGrant){
		SendInfoMessage(0, QStringLiteral("OAuth grant %1 issued to client %2").arg(QString::fromUtf8(grantId), client.value("clientId").toString()), s_logCategory);
	}

	QJsonObject body;
	body["access_token"] = QString::fromLatin1(accessToken.rawToken);
	body["token_type"] = QStringLiteral("Bearer");
	body["expires_in"] = m_settings.accessTokenLifetime;
	body["refresh_token"] = QString::fromLatin1(refreshToken);
	if (!idToken.isEmpty()){
		body["id_token"] = QString::fromLatin1(idToken);
		body["scope"] = grant.value("scope");
	}

	return CreateJsonResponse(HS_OK, body);
}


QByteArray COAuthAuthorizationServer::CreateIdToken(const QByteArray& clientId, const IssuedCode& issuedCode) const
{
	if (!IsOpenIdConnectEnabled() || !issuedCode.scopes.contains(s_openIdScope)){
		return QByteArray();
	}

	const qint64 now = GetNow().toSecsSinceEpoch();

	QJsonObject claims;
	claims["iss"] = m_settings.issuerUrl;
	claims["sub"] = QString::fromUtf8(issuedCode.userId);
	claims["aud"] = QString::fromUtf8(clientId);
	claims["iat"] = now;
	claims["exp"] = now + qMax(60, m_settings.idTokenLifetime);
	if (issuedCode.authTime.isValid()){
		claims["auth_time"] = issuedCode.authTime.toSecsSinceEpoch();
	}

	if (!issuedCode.nonce.isEmpty()){
		claims["nonce"] = QString::fromUtf8(issuedCode.nonce);
	}

	AddUserClaims(claims, issuedCode.scopes, issuedCode.login, issuedCode.name, issuedCode.email);

	QJsonObject header;
	header["alg"] = m_signingPublicKey.value("alg");
	header["kid"] = m_signingPublicKey.value("kid");
	header["typ"] = QStringLiteral("JWT");

	QString errorMessage;
	const QByteArray retVal = imtcrypt::CJsonWebSignature::Sign(header, claims, m_settings.idTokenSigningKey, &errorMessage);
	if (retVal.isEmpty()){
		SendErrorMessage(0, QStringLiteral("The ID token could not be signed: %1").arg(errorMessage), s_logCategory);
	}

	return retVal;
}


void COAuthAuthorizationServer::AddUserClaims(QJsonObject& claims, const QStringList& scopes, const QString& login, const QString& name, const QString& email)
{
	if (scopes.contains(s_profileScope)){
		if (!name.isEmpty()){
			claims["name"] = name;
		}

		if (!login.isEmpty()){
			claims["preferred_username"] = login;
		}
	}

	if (scopes.contains(s_emailScope) && !email.isEmpty()){
		claims["email"] = email;
	}
}


bool COAuthAuthorizationServer::RevokeGrant(QJsonObject grant, const QString& reason)
{
	const QByteArray grantId = grant.value("grantId").toString().toUtf8();
	const QByteArray accessTokenId = grant.value("accessTokenId").toString().toUtf8();

	// The access token ends first: a grant that stays unmarked is ended again by the next request
	if (!accessTokenId.isEmpty()){
		bool isTokenEnded = false;
		if (m_tokenManagerPtr != nullptr){
			// A token that cannot be revoked has ended when it is revoked already or removed
			isTokenEnded = m_tokenManagerPtr->RevokeToken(accessTokenId)
						|| m_tokenManagerPtr->DeleteActiveToken(accessTokenId) != IPersonalAccessTokenManager::DR_FAILED;
		}

		if (!isTokenEnded){
			SendErrorMessage(0, QStringLiteral("The access token of OAuth grant %1 could not be revoked").arg(QString::fromUtf8(grantId)), s_logCategory);

			return false;
		}
	}

	grant["revoked"] = true;
	grant["revokedAt"] = ToIsoString(GetNow());
	grant["revokedReason"] = reason;

	if (!WriteRecord(m_grantCollectionPtr, s_grantTypeId, grantId, grant, false)){
		SendErrorMessage(0, QStringLiteral("OAuth grant %1 could not be marked as revoked").arg(QString::fromUtf8(grantId)), s_logCategory);

		return false;
	}

	SendInfoMessage(0, QStringLiteral("OAuth grant %1 ended: %2").arg(QString::fromUtf8(grantId), reason), s_logCategory);

	return true;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::CreateJsonResponse(HttpStatus status, const QJsonObject& body)
{
	HttpResponse response;
	response.status = status;
	response.contentType = QByteArrayLiteral("application/json");
	response.body = QJsonDocument(body).toJson(QJsonDocument::Compact);
	AddSecurityHeaders(response);

	return response;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::CreateErrorResponse(HttpStatus status, const QString& error, const QString& description)
{
	QJsonObject body;
	body["error"] = error;
	body["error_description"] = description;

	return CreateJsonResponse(status, body);
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::CreatePageResponse(HttpStatus status, const QString& title, const QString& message)
{
	const QString page = QStringLiteral(
				"<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
				"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
				"<title>%1</title>"
				"<style>body{font-family:'Segoe UI',sans-serif;margin:0;display:flex;align-items:center;justify-content:center;min-height:100vh;background:#f5f5f5;color:#202020}"
				"main{max-width:420px;padding:32px;background:#fff;border:1px solid #ddd;border-radius:8px;text-align:center}"
				"h1{font-size:20px;margin:0 0 12px}p{margin:0;line-height:1.5}</style>"
				"</head><body><main><h1>%1</h1><p>%2</p></main></body></html>")
				.arg(title.toHtmlEscaped(), message.toHtmlEscaped());

	HttpResponse response;
	response.status = status;
	response.contentType = QByteArrayLiteral("text/html; charset=utf-8");
	response.body = page.toUtf8();
	AddSecurityHeaders(response);

	return response;
}


COAuthAuthorizationServer::HttpResponse COAuthAuthorizationServer::CreateRedirect(const QString& redirectUri, const QMap<QString, QString>& parameters) const
{
	QUrl url(redirectUri);
	QUrlQuery query(url);
	for (auto iterator = parameters.cbegin(); iterator != parameters.cend(); ++iterator){
		query.addQueryItem(iterator.key(), QString::fromUtf8(QUrl::toPercentEncoding(iterator.value())));
	}

	// The client checks who answers (RFC 9207)
	query.addQueryItem(QStringLiteral("iss"), QString::fromUtf8(QUrl::toPercentEncoding(m_settings.issuerUrl)));
	url.setQuery(query);

	HttpResponse response;
	response.status = HS_FOUND;
	response.headers.insert("location", url.toString(QUrl::FullyEncoded).toUtf8());
	AddSecurityHeaders(response);

	return response;
}


void COAuthAuthorizationServer::AddSecurityHeaders(HttpResponse& response, const QString& callbackUri)
{
	response.headers.insert("cache-control", "no-store");
	response.headers.insert("pragma", "no-cache");
	response.headers.insert("x-frame-options", "DENY");
	response.headers.insert("x-content-type-options", "nosniff");
	response.headers.insert("referrer-policy", "no-referrer");

	QByteArray contentSecurityPolicy = QByteArrayLiteral("default-src 'none'; style-src 'unsafe-inline'; form-action 'self'");
	const QUrl callbackUrlValue(callbackUri, QUrl::StrictMode);
	if (!callbackUri.isEmpty() && callbackUrlValue.isValid() && !callbackUrlValue.host().isEmpty()){
		contentSecurityPolicy.append(' ');
		contentSecurityPolicy += GetOrigin(callbackUrlValue).toUtf8();
	}
	contentSecurityPolicy += QByteArrayLiteral("; frame-ancestors 'none'; base-uri 'none'");
	response.headers.insert("content-security-policy", contentSecurityPolicy);
}


QByteArray COAuthAuthorizationServer::CreateRandomString(int length)
{
	static const char s_alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

	QByteArray retVal;
	retVal.reserve(length);

	QRandomGenerator* generatorPtr = QRandomGenerator::system();
	for (int index = 0; index < length; ++index){
		retVal.append(s_alphabet[generatorPtr->bounded(64)]);
	}

	return retVal;
}


bool COAuthAuthorizationServer::AreSecretsEqual(const QByteArray& first, const QByteArray& second)
{
	if (first.isEmpty() || first.size() != second.size()){
		return false;
	}

	unsigned char difference = 0;
	for (int index = 0; index < first.size(); ++index){
		difference |= static_cast<unsigned char>(first.at(index) ^ second.at(index));
	}

	return difference == 0;
}


void COAuthAuthorizationServer::RemoveExpiredEntries()
{
	const QDateTime now = GetNow();

	for (auto iterator = m_pendingRequests.begin(); iterator != m_pendingRequests.end();){
		iterator = (iterator->expiresAt <= now) ? m_pendingRequests.erase(iterator) : std::next(iterator);
	}

	for (auto iterator = m_codes.begin(); iterator != m_codes.end();){
		iterator = (iterator->expiresAt <= now) ? m_codes.erase(iterator) : std::next(iterator);
	}

	// A used code is remembered as long as it could have been used
	for (auto iterator = m_usedCodes.begin(); iterator != m_usedCodes.end();){
		iterator = (iterator->second <= now) ? m_usedCodes.erase(iterator) : std::next(iterator);
	}
}


} // namespace imtauth
