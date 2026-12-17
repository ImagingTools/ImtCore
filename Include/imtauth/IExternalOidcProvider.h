// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>
#include <QtCore/QPair>
#include <QtCore/QStringList>

// ACF includes
#include <istd/IPolymorphic.h>
#include <istd/TInterfacePtr.h>


namespace imtauth
{


/**
	Configuration of an external identity provider used for "Sign in with ..." (OAuth 2.0
	authorization code flow, OpenID Connect where the provider supports it).

	The server is a confidential client: it keeps the client secret and exchanges the
	authorization code itself, so the code and the provider tokens never reach the UI client.

	\ingroup Authorization
*/
class IExternalOidcProvider: virtual public istd::IPolymorphic
{
public:
	typedef QList<QPair<QString, QString>> QueryItems;

	/**
		Unique provider ID used in the API and stored with linked accounts (e.g. "google").
	*/
	virtual QByteArray GetProviderId() const = 0;

	/**
		Name shown on the sign-in button.
	*/
	virtual QString GetProviderName() const = 0;

	/**
		Brand of the provider: "Google", "Apple", "Facebook", "Microsoft" or "Generic". The UI styles the button by it.
	*/
	virtual QByteArray GetProviderType() const = 0;

	virtual QString GetAuthorizationEndpoint() const = 0;
	virtual QString GetTokenEndpoint() const = 0;

	/**
		Endpoint returning the account claims for the access token.
		Empty if the claims are taken from the ID token only.
	*/
	virtual QString GetUserInfoEndpoint() const = 0;

	/**
		Accepted values of the 'iss' claim of the ID token. Empty disables the check.
		An issuer with the placeholder "{tenantid}" (Microsoft Entra ID, several tenants) is completed with the 'tid'
		claim of the token; it needs GetTenantIds, without them no token is accepted.
	*/
	virtual QStringList GetIssuers() const = 0;

	/**
		Directories (tenants) whose accounts may sign in, compared with the 'tid' claim of the tokens.
		Empty: the claim is not checked.
	*/
	virtual QStringList GetTenantIds() const = 0;

	virtual QByteArray GetClientId() const = 0;
	virtual QByteArray GetClientSecret() const = 0;

	/**
		Certificate registered at the provider (PEM) and its RSA private key (PEM). With them the server authenticates
		with a signed client assertion (private_key_jwt, RFC 7523) instead of the client secret.
	*/
	virtual QByteArray GetClientCertificate() const = 0;
	virtual QByteArray GetClientPrivateKey() const = 0;

	/**
		Space-separated scopes requested from the provider.
	*/
	virtual QString GetScopes() const = 0;

	/**
		Additional query items of the authorization request (e.g. response_mode=form_post).
	*/
	virtual QueryItems GetAuthorizationParams() const = 0;

	/**
		Name of the claim holding the account identifier ('sub' for OpenID Connect providers).
		Several names separated by spaces make one identifier of the values joined by '/'
		(Microsoft Entra ID: "tid oid", the tenant and the object ID of the account).
	*/
	virtual QString GetSubjectClaim() const = 0;

	/**
		True if the provider issues an ID token, so a nonce is sent and verified.
	*/
	virtual bool IsOpenIdConnect() const = 0;

	virtual bool IsPkceSupported() const = 0;

	/**
		True if every e-mail the provider returns is verified, even without an 'email_verified' claim.
	*/
	virtual bool IsEmailVerifiedByProvider() const = 0;

	/**
		URL of the JSON Web Key Set that signs the ID tokens. Empty to take \c jwks_uri of the discovery document.
	*/
	virtual QString GetJwksUri() const = 0;

	/**
		True if the endpoints that are not set are read from the discovery document of the issuer
		(\c <issuer>/.well-known/openid-configuration, OpenID Connect Discovery 1.0).
	*/
	virtual bool IsDiscoveryEnabled() const = 0;

	/**
		Endpoint for the sign-out at the provider (OpenID Connect RP-Initiated Logout 1.0).
		Empty to take \c end_session_endpoint of the discovery document, if any.
	*/
	virtual QString GetEndSessionEndpoint() const = 0;

	/**
		E-mail domains of the organization signing in with the provider (e.g. "example.com"), lower case.
		A user entering an e-mail of such a domain is sent to the provider (home realm discovery).
	*/
	virtual QStringList GetEmailDomains() const = 0;

	/**
		True if the users of the e-mail domains may sign in with this provider only: their password sign-in is refused.
	*/
	virtual bool IsPasswordSignInDisabled() const = 0;

	/**
		Name of the claim holding the groups of the account (e.g. "groups"). Empty: no groups are taken over.
	*/
	virtual QString GetGroupsClaim() const = 0;

	typedef QList<QPair<QString, QByteArray>> GroupMappings;

	/**
		Pairs of an external group (value of the groups claim) and the ID of the internal user group it gives.
	*/
	virtual GroupMappings GetGroupMappings() const = 0;

	/**
		Values of the 'amr' claim that prove a sign-in with more than one factor at the provider (RFC 8176), e.g. "mfa".
	*/
	virtual QStringList GetMultiFactorMethods() const = 0;

	/**
		Values of the 'acr' claim that prove a sign-in with more than one factor at the provider.
	*/
	virtual QStringList GetMultiFactorContexts() const = 0;
};


typedef istd::TSharedInterfacePtr<IExternalOidcProvider> IExternalOidcProviderSharedPtr;


} // namespace imtauth


