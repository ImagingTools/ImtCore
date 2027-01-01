// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <functional>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QStringList>

// ACF includes
#include <ilog/CLoggerBase.h>

// ImtCore includes
#include <imtauth/IOAuthUserAuthenticator.h>
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtbase/IObjectCollection.h>


namespace imtauth
{


/**
	OAuth 2.1 authorization server for the clients of the users, e.g. Claude connecting to the MCP endpoint.

	- Authorization code flow with PKCE (S256 only), a sign-in and consent page of the server.
	- Dynamic client registration (RFC 7591) for public and confidential clients whose redirect URIs are
	  loopback addresses or on an allowed host; clients registered with the token of an administrator may use
	  any redirect URI.
	- The access token is a personal access token of the user, bound to the product of the requested resource
	  (RFC 8707) and to one organization the user chooses at the sign-in (or to none), and limited to the permissions
	  the user had there at the sign-in. Every server that checks personal access tokens accepts it, and the user
	  sees and revokes it with the other tokens.
	- Refresh tokens rotate; a refresh token used twice ends the grant (RFC 9700). A grant ends as well when the
	  user revokes its access token.
	- Revocation (RFC 7009) and the metadata of the server (RFC 8414).
	- OpenID Connect once a signing key is set: an ID token for the scope \c openid, the keys of the server
	  (\c jwks_uri) and the user info endpoint; the claims are those of the sign-in.

	The class knows HTTP only as data: the servlet passes the request and sends the answer.
	Secrets (codes, tokens, client secrets, passwords) are never logged and never stored in clear text.

	\ingroup imtauth
*/
class COAuthAuthorizationServer: public ilog::CLoggerBase
{
public:
	enum
	{
		MAX_PENDING_REQUESTS = 1000,
		MAX_SIGN_IN_ATTEMPTS = 5,
		MAX_REDIRECT_URIS = 10,
		MAX_CLIENT_NAME_LENGTH = 100,
		MAX_REFRESH_TOKEN_ROTATIONS = 5000,
		MAX_BODY_SIZE = 64 * 1024
	};

	enum HttpStatus
	{
		HS_OK = 200,
		HS_CREATED = 201,
		HS_FOUND = 302,
		HS_BAD_REQUEST = 400,
		HS_UNAUTHORIZED = 401,
		HS_FORBIDDEN = 403,
		HS_NOT_FOUND = 404,
		HS_METHOD_NOT_ALLOWED = 405,
		HS_PAYLOAD_TOO_LARGE = 413,
		HS_TOO_MANY_REQUESTS = 429,
		HS_INTERNAL_ERROR = 500
	};

	struct Settings
	{
		/// Issuer, e.g. https://auth.example.com, without a trailing slash
		QString issuerUrl;
		/// Path of the endpoints below the issuer, e.g. /Puma/oauth
		QString endpointPath;
		/// Resource and product used when the client names no resource
		QString defaultResourceUrl;
		QByteArray defaultProductId;
		/// Further resources (e.g. the MCP endpoints of the products using this server) and their products
		QMap<QString, QByteArray> resourceProducts;
		/// Names of the products shown on the sign-in page
		QMap<QByteArray, QString> productNames;
		int accessTokenLifetime = 3600;
		int refreshTokenIdleLifetime = 30 * 24 * 3600;
		int refreshTokenMaxLifetime = 180 * 24 * 3600;
		int codeLifetime = 120;
		int requestLifetime = 600;
		bool isDynamicRegistrationEnabled = true;
		/// Hosts of the HTTPS redirect URIs of dynamically registered clients; loopback addresses are always allowed
		QStringList allowedRedirectHosts = {QStringLiteral("claude.ai"), QStringLiteral("claude.com")};
		int maxRegistrationsPerHour = 100;
		/// Private key in PEM signing the ID tokens (RSA, P-256 or Ed25519); empty: no OpenID Connect
		QByteArray idTokenSigningKey;
		int idTokenLifetime = 600;
	};

	struct HttpRequest
	{
		QByteArray method;
		/// Parameters of the query
		QMap<QByteArray, QByteArray> query;
		/// Headers with lower case names
		QMap<QByteArray, QByteArray> headers;
		QByteArray body;
	};

	struct HttpResponse
	{
		HttpStatus status = HS_OK;
		QByteArray contentType;
		QByteArray body;
		QMap<QByteArray, QByteArray> headers;
	};

	COAuthAuthorizationServer();

	void SetSettings(const Settings& settings);
	const Settings& GetSettings() const;
	void SetTokenManager(IPersonalAccessTokenManager* tokenManagerPtr);
	void SetClientCollection(imtbase::IObjectCollection* collectionPtr);
	void SetGrantCollection(imtbase::IObjectCollection* collectionPtr);
	void SetUserAuthenticator(const IOAuthUserAuthenticator* authenticatorPtr);
	/// Clock of the server, replaceable for tests
	void SetClock(const std::function<QDateTime()>& clock);

	HttpResponse HandleMetadata() const;
	HttpResponse HandleRegister(const HttpRequest& request);
	HttpResponse HandleAuthorize(const HttpRequest& request);
	HttpResponse HandleToken(const HttpRequest& request);
	HttpResponse HandleRevoke(const HttpRequest& request);
	/// Public keys of the ID tokens (JSON Web Key Set)
	HttpResponse HandleJwks() const;
	/// Claims of the user of an access token issued with the scope openid
	HttpResponse HandleUserInfo(const HttpRequest& request) const;
	/// OpenID Connect is offered: the signing key could be read
	bool IsOpenIdConnectEnabled() const;

	/**
		Product of a resource: the default product for an empty resource, empty for an unknown one.
	*/
	QByteArray FindResourceProduct(const QString& resource) const;

	static QString NormalizeResourceUrl(const QString& url);
	static bool IsLoopbackRedirectUri(const QUrl& url);
	static QByteArray CreateCodeChallenge(const QByteArray& codeVerifier);
	static QByteArray HashSecret(const QByteArray& secret);
	static QMap<QByteArray, QByteArray> ParseForm(const QByteArray& body);

	/// Actions of the forms that check a password or a code. The request limit counts a sign-in by these names in the body
	static const QByteArray s_signInAction;
	static const QByteArray s_externalSignInAction;
	static const QByteArray s_clientTypeId;
	static const QByteArray s_grantTypeId;

protected:
	struct PendingRequest
	{
		QByteArray clientId;
		QString clientName;
		QString redirectUri;
		QByteArray state;
		QByteArray codeChallenge;
		QString resource;
		QByteArray productId;
		QDateTime expiresAt;
		int attemptCount = 0;
		/// Requested scopes and the nonce of OpenID Connect
		QStringList scopes;
		QByteArray nonce;
		/// Set once the user signed in, while the user chooses the organization
		QByteArray userId;
		QList<IOAuthUserAuthenticator::Organization> organizations;
		/// Sign-in with an external provider started on the page
		QByteArray externalLoginId;
		QString externalProviderName;
		QString externalAuthorizationUrl;
		QDateTime authTime;
		QString login;
		QString name;
		QString email;
	};

	struct IssuedCode
	{
		QByteArray clientId;
		QString redirectUri;
		QByteArray codeChallenge;
		QString resource;
		QByteArray productId;
		QByteArray userId;
		QByteArrayList permissions;
		/// Organization of the tokens, empty outside of any organization
		QByteArray tenantId;
		QString tenantName;
		QDateTime expiresAt;
		QStringList scopes;
		QByteArray nonce;
		QDateTime authTime;
		QString login;
		QString name;
		QString email;
	};

	enum ClientAuthentication
	{
		CA_OK,
		CA_INVALID,
		CA_FAILED
	};

	QDateTime GetNow() const;
	/**
		Read a record. A record that cannot be read counts as missing: every caller then refuses.
	*/
	bool ReadRecord(imtbase::IObjectCollection* collectionPtr, const QByteArray& id, QJsonObject& data) const;
	bool WriteRecord(imtbase::IObjectCollection* collectionPtr, const QByteArray& typeId, const QByteArray& id, const QJsonObject& data, bool isNew) const;
	ClientAuthentication AuthenticateClient(const HttpRequest& request, const QMap<QByteArray, QByteArray>& params, QJsonObject& client) const;
	bool IsRedirectUriRegistered(const QJsonObject& client, const QString& redirectUri) const;
	bool IsRedirectUriAllowed(const QString& redirectUri, bool isManual) const;

	HttpResponse ShowAuthorizationPage(const QByteArray& requestId, const PendingRequest& pending, const QString& message) const;
	/**
		Page of the second step: the signed-in user chooses the organization the tokens work in.
	*/
	HttpResponse ShowOrganizationPage(const QByteArray& requestId, const PendingRequest& pending, const QString& message) const;
	/**
		Finish the sign-in with the chosen organization: the code goes back to the client and the request ends.
	*/
	HttpResponse IssueCode(const QByteArray& requestId, const PendingRequest& pending, const QByteArray& userId, const IOAuthUserAuthenticator::Organization& organization);
	HttpResponse CompleteAuthorization(const HttpRequest& request);
	/**
		Page of an external sign-in: the link to the provider and the button that continues after it.
	*/
	HttpResponse ShowExternalSignInPage(const QByteArray& requestId, const PendingRequest& pending, const QString& message) const;
	HttpResponse BeginExternalSignIn(const QByteArray& requestId, PendingRequest pending, const QMap<QByteArray, QByteArray>& params);
	HttpResponse ContinueExternalSignIn(const QByteArray& requestId, PendingRequest pending, const QMap<QByteArray, QByteArray>& params, const QByteArray& browserKey);
	/**
		A signed-in user: the code goes back, or the user chooses the organization; the same after a password or an external sign-in.
	*/
	HttpResponse FinishSignIn(const QByteArray& requestId, PendingRequest pending, const IOAuthUserAuthenticator::AuthenticationResult& result, const QString& login);
	/**
		Count a refused sign-in; the request ends after MAX_SIGN_IN_ATTEMPTS.
		\return true if the request ended
	*/
	bool CountFailedAttempt(const QByteArray& requestId);
	HttpResponse ExchangeCode(const QMap<QByteArray, QByteArray>& params, const QJsonObject& client);
	HttpResponse RefreshGrant(const QMap<QByteArray, QByteArray>& params, const QJsonObject& client);

	/**
		Issue an access token of the user and store the grant: a new one, or the given one with a rotated refresh token.
	*/
	HttpResponse IssueTokens(const QJsonObject& client, QJsonObject grant, const QByteArrayList& permissions, bool isNewGrant, const QByteArray& idToken = QByteArray());

	/**
		ID token of an exchanged code (OpenID Connect Core 3.1.3.6), empty without the scope openid or a signing key.
	*/
	QByteArray CreateIdToken(const QByteArray& clientId, const IssuedCode& issuedCode) const;
	/**
		Claims of the scopes \c profile and \c email of a grant or code.
	*/
	static void AddUserClaims(QJsonObject& claims, const QStringList& scopes, const QString& login, const QString& name, const QString& email);

	/**
		End a grant: revoke its access token, then mark the grant revoked.
		\return False if the access token could not be ended or the grant could not be written; the grant then stays unmarked, so the next request ends it again.
	*/
	bool RevokeGrant(QJsonObject grant, const QString& reason);

	static HttpResponse CreateJsonResponse(HttpStatus status, const QJsonObject& body);
	static HttpResponse CreateErrorResponse(HttpStatus status, const QString& error, const QString& description);
	static HttpResponse CreatePageResponse(HttpStatus status, const QString& title, const QString& message);
	HttpResponse CreateRedirect(const QString& redirectUri, const QMap<QString, QString>& parameters) const;
	static void AddSecurityHeaders(HttpResponse& response, const QString& callbackUri = QString());
	static QByteArray CreateRandomString(int length);
	static bool AreSecretsEqual(const QByteArray& first, const QByteArray& second);

	void RemoveExpiredEntries();

private:
	Settings m_settings;
	IPersonalAccessTokenManager* m_tokenManagerPtr;
	imtbase::IObjectCollection* m_clientCollectionPtr;
	imtbase::IObjectCollection* m_grantCollectionPtr;
	const IOAuthUserAuthenticator* m_authenticatorPtr;
	std::function<QDateTime()> m_clock;
	/// Public key of idTokenSigningKey with kid and alg; empty without OpenID Connect
	QJsonObject m_signingPublicKey;

	mutable QMutex m_mutex;
	/// Serializes the changes of grants and the exchange of codes, so a refresh token is rotated and a code used once; taken before m_mutex
	QMutex m_grantMutex;
	QMap<QByteArray, PendingRequest> m_pendingRequests;
	QMap<QByteArray, IssuedCode> m_codes;
	/// Used codes and the grants issued with them until the codes expire, to end a grant whenever its code is used again
	QMap<QByteArray, QPair<QByteArray, QDateTime>> m_usedCodes;
	QList<QDateTime> m_registrationTimes;
};


} // namespace imtauth

