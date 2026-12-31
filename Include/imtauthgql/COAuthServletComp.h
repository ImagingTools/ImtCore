// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QReadWriteLock>

// ACF includes
#include <ibase/IApplicationInfo.h>
#include <iprm/IEnableableParam.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtauth/COAuthAuthorizationServer.h>
#include <imtauth/IOAuthUserAuthenticator.h>
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtbase/IObjectCollection.h>
#include <imtgql/IGqlContextCreator.h>
#include <imtgql/IGqlRequestHandler.h>
#include <imtrest/CHttpServletCompBase.h>


namespace imtauthgql
{


class COAuthServletCompBase: public imtrest::CHttpServletCompBase
{
public:
	typedef imtrest::CHttpServletCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(COAuthServletCompBase);
		I_ASSIGN(m_issuerUrlParamCompPtr, "IssuerUrlParam", "Public URL of the server from the settings; used instead of IssuerUrl when not empty", false, "OAuthIssuerUrl");
		I_ASSIGN(m_issuerUrlAttrPtr, "IssuerUrl", "Public URL of the server, e.g. https://auth.example.com; OAuth is off when it and IssuerUrlParam are empty", true, "");
		I_ASSIGN(m_dynamicRegistrationParamCompPtr, "DynamicRegistrationParam", "Self-registration of clients from the settings; used instead of DynamicRegistrationEnabled when set", false, "OAuthDynamicRegistrationEnabled");
		I_ASSIGN(m_defaultResourceUrlAttrPtr, "DefaultResourceUrl", "Resource of the application; empty: <IssuerUrl>/<application>/mcp", true, "");
		I_ASSIGN_MULTI_0(m_resourceUrlsAttrPtr, "ResourceUrls", "Further resources, e.g. the MCP endpoints of the products signing in through this server", false);
		I_ASSIGN_MULTI_0(m_resourceProductIdsAttrPtr, "ResourceProductIds", "Products of the further resources, in the same order", false);
		I_ASSIGN(m_accessTokenLifetimeAttrPtr, "AccessTokenLifetime", "Lifetime of an access token in seconds", true, 3600);
		I_ASSIGN(m_refreshTokenIdleLifetimeAttrPtr, "RefreshTokenIdleLifetime", "Days a connection lasts without use", true, 30);
		I_ASSIGN(m_refreshTokenMaxLifetimeAttrPtr, "RefreshTokenMaxLifetime", "Days a connection lasts at most; then the user signs in again", true, 180);
		I_ASSIGN(m_openIdConnectAttrPtr, "OpenIdConnectEnabled", "Issue ID tokens for the scope openid and serve the keys and the user info endpoint", true, true);
		I_ASSIGN(m_idTokenSigningKeyParamCompPtr, "IdTokenSigningKeyParam", "Private key in PEM signing the ID tokens, from the settings; empty: a key created at the start, valid until the server stops", false, "OAuthIdTokenSigningKey");
	I_END_COMPONENT;

protected:
	I_REF(iprm::ITextParam, m_issuerUrlParamCompPtr);
	I_TEXTATTR(m_issuerUrlAttrPtr);
	I_REF(iprm::IEnableableParam, m_dynamicRegistrationParamCompPtr);
	I_TEXTATTR(m_defaultResourceUrlAttrPtr);
	I_MULTITEXTATTR(m_resourceUrlsAttrPtr);
	I_MULTIATTR(QByteArray, m_resourceProductIdsAttrPtr);
	I_ATTR(int, m_accessTokenLifetimeAttrPtr);
	I_ATTR(int, m_refreshTokenIdleLifetimeAttrPtr);
	I_ATTR(int, m_refreshTokenMaxLifetimeAttrPtr);
	I_ATTR(bool, m_openIdConnectAttrPtr);
	I_REF(iprm::ITextParam, m_idTokenSigningKeyParamCompPtr);
};


/**
	HTTP endpoints of the OAuth authorization server (imtauth::COAuthAuthorizationServer):

	- GET  /.well-known/oauth-authorization-server (also with a path suffix) and /.well-known/openid-configuration
	- POST /<application>/oauth/register
	- GET and POST /<application>/oauth/authorize (sign-in and consent page)
	- POST /<application>/oauth/token
	- POST /<application>/oauth/revoke
	- GET  /<application>/oauth/jwks and GET or POST /<application>/oauth/userinfo (OpenID Connect)

	The sign-in runs the GraphQL query Authorization of the application, so lockout, disabled accounts, expired
	passwords and LDAP apply as in the client. The permissions are read outside of any organization and in each
	organization open to the user (SelectTenant): the user chooses one, and the issued token works there with the
	permissions the user may give a personal access token of the product (GetUserPermissions). The session of the
	sign-in is closed right away.

	The server needs the personal access tokens in its own database: on a product server that signs in through
	Puma, the authorization server runs in Puma and the product names Puma in the metadata of its resource.

	\ingroup imtauthgql
*/
class COAuthServletComp:
			public COAuthServletCompBase,
			virtual public imtauth::IOAuthUserAuthenticator
{
public:
	typedef COAuthServletCompBase BaseClass;

	I_BEGIN_COMPONENT(COAuthServletComp);
		I_REGISTER_INTERFACE(imtauth::IOAuthUserAuthenticator);
		I_ASSIGN(m_tokenManagerCompPtr, "PersonalAccessTokenManager", "Manager of the personal access tokens (local, not the client of another server)", true, "PersonalAccessTokenManager");
		I_ASSIGN(m_clientCollectionCompPtr, "ClientCollection", "Registered clients", true, "OAuthClientCollection");
		I_ASSIGN(m_grantCollectionCompPtr, "GrantCollection", "Grants of the users", true, "OAuthGrantCollection");
		I_ASSIGN(m_gqlContextCreatorCompPtr, "GqlContextCreator", "Creates the context of a GraphQL request from its headers", true, "AuthenticationManager");
		I_ASSIGN_MULTI_0(m_requestHandlersCompPtr, "RequestHandlers", "GraphQL handlers of Authorization, GetUserPermissions, GetMembershipsByUser, GetMembership, SelectTenant, GetTenant and Logout; with ExternalSignInEnabled also GetExternalLoginProviders, BeginExternalLogin and CompleteExternalLogin", true);
		I_ASSIGN(m_dynamicRegistrationAttrPtr, "DynamicRegistrationEnabled", "Clients may register themselves (RFC 7591)", true, true);
		I_ASSIGN_MULTI_0(m_allowedRedirectHostsAttrPtr, "AllowedRedirectHosts", "HTTPS hosts of the redirect URIs of self-registered clients; empty: claude.ai and claude.com", false);
		I_ASSIGN(m_maxRegistrationsPerHourAttrPtr, "MaxRegistrationsPerHour", "Self-registrations per hour", true, 100);
		I_ASSIGN(m_clientManagementPermissionAttrPtr, "ClientManagementPermission", "Permission to register clients with any redirect URI; administrators hold it", true, "/Administration/OAuth/ManageClients");
		I_ASSIGN(m_externalSignInEnabledAttrPtr, "ExternalSignInEnabled", "Offer the external identity providers of the application on the sign-in page", true, false);
	I_END_COMPONENT;

	// reimplemented (imthttp::IRequestServlet)
	virtual bool IsCommandSupported(const QByteArray& commandId) const override;

	// reimplemented (imtauth::IOAuthUserAuthenticator)
	virtual AuthenticationResult Authenticate(
				const QString& login,
				const QString& password,
				const QString& secondFactorCode,
				const QByteArray& productId,
				bool isSystemUseNotificationAccepted) const override;
	virtual bool GetSystemUseNotification(SystemUseNotification& notification) const override;
	virtual bool CanManageClients(const QByteArray& accessToken) const override;
	virtual QList<ExternalProvider> GetExternalProviders() const override;
	virtual bool BeginExternalSignIn(
				const QByteArray& providerId,
				const QByteArray& productId,
				bool isSystemUseNotificationAccepted,
				QByteArray& loginId,
				QString& authorizationUrl,
				QString& message) const override;
	virtual AuthenticationResult CompleteExternalSignIn(
				const QByteArray& loginId,
				const QString& secondFactorCode,
				const QByteArray& productId,
				const QByteArray& browserKey) const override;

	enum Endpoint
	{
		E_NONE,
		E_METADATA,
		E_REGISTER,
		E_AUTHORIZE,
		E_TOKEN,
		E_REVOKE,
		E_JWKS,
		E_USERINFO
	};

	/**
		Endpoint of a path: the application ID is the first segment of the paths below it.
	*/
	static Endpoint GetEndpoint(const QByteArray& path, const QByteArray& applicationId);

	/**
		The form signs in, but the request limit (\c imtrest::CRateLimitedServletComp) does not find the sign-in in its body.
	*/
	static bool IsSignInHidden(const QByteArray& body);

protected:
	// reimplemented (imtrest::CHttpServletCompBase)
	virtual imthttp::ConstResponsePtr OnGet(
				const QByteArray& commandId,
				const imthttp::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imthttp::CHttpRequest& request) const override;
	virtual imthttp::ConstResponsePtr OnPost(
				const QByteArray& commandId,
				const imthttp::IRequest::CommandParams& commandParams,
				const HeadersMap& headers,
				const imthttp::CHttpRequest& request) const override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	imthttp::ConstResponsePtr HandleRequest(const QByteArray& method, const QByteArray& commandId, const HeadersMap& headers, const imthttp::CHttpRequest& request) const;
	imthttp::ConstResponsePtr SendResponse(const imtauth::COAuthAuthorizationServer::HttpResponse& response, const imthttp::IRequest& request) const;
	QByteArray GetApplicationId() const;
	QString GetIssuerUrl() const;
	bool IsEnabled() const;

	/**
		Settings of the server from the attributes and the current settings of the application.
	*/
	imtauth::COAuthAuthorizationServer::Settings CreateSettings() const;

	/**
		Take over changed settings; the caller holds no lock.
	*/
	void UpdateSettings() const;

	/**
		Add the permissions of the user for the product in the organization of the session.
		\return False if they could not be read.
	*/
	bool ReadUserPermissions(const QByteArray& sessionToken, const QByteArray& productId, QByteArrayList& permissions) const;

	/**
		Name of the organization of the session, shown on the sign-in page; its ID if the name cannot be read.
	*/
	QString ReadTenantName(const QByteArray& sessionToken, const QByteArray& tenantId) const;

	/**
		Name and e-mail of the user of the session, the claims of the ID token; left empty if they cannot be read.
	*/
	void ReadUserClaims(const QByteArray& sessionToken, AuthenticationResult& result) const;

	/**
		The user of a sign-in (the payload of Authorization): its claims and, outside of any organization and in each of its
		organizations, its permissions in the product. The session of the sign-in is closed.
		\param secondFactorMessage	Message for the user when the code of the second factor is still needed.
	*/
	AuthenticationResult ReadSignedInUser(const QJsonObject& authorization, const QByteArray& productId, const QString& secondFactorMessage) const;

	/**
		Run a GraphQL request with the given access token (empty: anonymous) in the context of this application.
		A product of a resource is named in the input of the request only: as the product of the context it would need the token of its server.
		\return False if it failed; message is the first error of the handler, for the user.
	*/
	bool ExecuteGql(const QByteArray& query, const QJsonObject& variables, const QByteArray& accessToken, QJsonObject& data, QString& message) const;

	I_REF(imtauth::IPersonalAccessTokenManager, m_tokenManagerCompPtr);
	I_REF(imtbase::IObjectCollection, m_clientCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_grantCollectionCompPtr);
	I_REF(imtgql::IGqlContextCreator, m_gqlContextCreatorCompPtr);
	I_MULTIREF(imtgql::IGqlRequestHandler, m_requestHandlersCompPtr);
	I_ATTR(bool, m_dynamicRegistrationAttrPtr);
	I_MULTITEXTATTR(m_allowedRedirectHostsAttrPtr);
	I_ATTR(int, m_maxRegistrationsPerHourAttrPtr);
	I_ATTR(QByteArray, m_clientManagementPermissionAttrPtr);
	I_ATTR(bool, m_externalSignInEnabledAttrPtr);
	/// Signs the ID tokens while IdTokenSigningKeyParam is empty
	QByteArray m_generatedSigningKey;
	/// Requests read the settings of the server; a change of the settings writes them
	mutable QReadWriteLock m_settingsLock;
	mutable imtauth::COAuthAuthorizationServer m_server;
};


} // namespace imtauthgql


