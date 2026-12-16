// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/ITextParam.h>

// ImtCore includes
#include <imtauth/IExternalOidcProvider.h>


namespace imtauth
{


/**
	Attributes of the external provider components that govern the accounts: e-mail domains, password sign-in,
	groups and the second factor. A class of its own: one component function can hold only a limited number of
	static objects (MSVC C2603), and the provider component reached it.
*/
class CExternalOidcProviderPolicyCompBase: public ilog::CLoggerComponentBase
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CExternalOidcProviderPolicyCompBase);
		I_ASSIGN_MULTI_0(m_emailDomainsAttrPtr, "EmailDomains", "E-mail domains whose users are sent to this provider", false);
		I_ASSIGN(m_emailDomainsParamCompPtr, "EmailDomainsParam", "E-mail domains from the settings, separated by commas or spaces, used instead of EmailDomains if not empty", false, "EmailDomainsParam");
		I_ASSIGN(m_isPasswordSignInDisabledAttrPtr, "PasswordSignInDisabled", "Users of the e-mail domains may only sign in with this provider", true, false);
		I_ASSIGN(m_groupsClaimAttrPtr, "GroupsClaim", "Claim holding the groups of the account, no groups are taken over if not set", false, "");
		I_ASSIGN_MULTI_0(m_externalGroupsAttrPtr, "ExternalGroups", "External groups, each giving the internal group at the same position of InternalGroupIds", false);
		I_ASSIGN_MULTI_0(m_internalGroupIdsAttrPtr, "InternalGroupIds", "IDs of the internal user groups given by the external groups", false);
		I_ASSIGN_MULTI_0(m_multiFactorMethodsAttrPtr, "MultiFactorMethods", "Values of the 'amr' claim proving a sign-in with several factors, 'mfa' if not set", false);
		I_ASSIGN_MULTI_0(m_multiFactorContextsAttrPtr, "MultiFactorContexts", "Values of the 'acr' claim proving a sign-in with several factors", false);
	I_END_COMPONENT;

protected:
	I_MULTIATTR(QString, m_emailDomainsAttrPtr);
	I_REF(iprm::ITextParam, m_emailDomainsParamCompPtr);
	I_ATTR(bool, m_isPasswordSignInDisabledAttrPtr);
	I_ATTR(QString, m_groupsClaimAttrPtr);
	I_MULTIATTR(QString, m_externalGroupsAttrPtr);
	I_MULTIATTR(QByteArray, m_internalGroupIdsAttrPtr);
	I_MULTIATTR(QString, m_multiFactorMethodsAttrPtr);
	I_MULTIATTR(QString, m_multiFactorContextsAttrPtr);
};


/**
	Common part of the external provider components: client registration and the attributes
	every provider has. Brand components only describe the endpoints of their provider.
*/
class CExternalOidcProviderCompBase:
			public CExternalOidcProviderPolicyCompBase,
			virtual public IExternalOidcProvider
{
public:
	typedef CExternalOidcProviderPolicyCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CExternalOidcProviderCompBase);
		I_REGISTER_INTERFACE(IExternalOidcProvider);
		I_ASSIGN(m_providerIdAttrPtr, "ProviderId", "Provider ID used in the API and stored with linked accounts, the brand default if not set", false, "");
		I_ASSIGN(m_providerNameAttrPtr, "ProviderName", "Name shown on the sign-in button, the brand name if not set", false, "");
		I_ASSIGN(m_clientIdAttrPtr, "ClientId", "Client ID registered at the provider, the provider is not offered without it", false, "");
		I_ASSIGN(m_clientSecretAttrPtr, "ClientSecret", "Client secret registered at the provider", false, "");
		I_ASSIGN(m_clientIdParamCompPtr, "ClientIdParam", "Client ID from the settings, used instead of ClientId if not empty", false, "ClientIdParam");
		I_ASSIGN(m_clientSecretParamCompPtr, "ClientSecretParam", "Client secret from the settings, used instead of ClientSecret if not empty", false, "ClientSecretParam");
		I_ASSIGN(m_scopesAttrPtr, "Scopes", "Space-separated scopes, the brand default if not set", false, "");
		I_ASSIGN(m_jwksUriAttrPtr, "JwksUri", "URL of the keys signing the ID tokens, the brand default or the discovery document if not set", false, "");
		I_ASSIGN(m_endSessionEndpointAttrPtr, "EndSessionEndpoint", "Sign-out endpoint of the provider, the discovery document if not set", false, "");
		I_ASSIGN(m_clientCertificateParamCompPtr, "ClientCertificateParam", "Certificate registered at the provider (PEM) from the settings, authenticates the server instead of the client secret", false, "ClientCertificateParam");
		I_ASSIGN(m_clientPrivateKeyParamCompPtr, "ClientPrivateKeyParam", "RSA private key of the client certificate (PEM) from the settings", false, "ClientPrivateKeyParam");
	I_END_COMPONENT;

	// reimplemented (imtauth::IExternalOidcProvider)
	virtual QByteArray GetProviderId() const override;
	virtual QString GetProviderName() const override;
	virtual QByteArray GetClientId() const override;
	virtual QByteArray GetClientSecret() const override;
	virtual QStringList GetTenantIds() const override;
	virtual QByteArray GetClientCertificate() const override;
	virtual QByteArray GetClientPrivateKey() const override;
	virtual QString GetScopes() const override;
	virtual QueryItems GetAuthorizationParams() const override;
	virtual QString GetJwksUri() const override;
	virtual bool IsDiscoveryEnabled() const override;
	virtual QString GetEndSessionEndpoint() const override;
	virtual QStringList GetEmailDomains() const override;
	virtual bool IsPasswordSignInDisabled() const override;
	virtual QString GetGroupsClaim() const override;
	virtual GroupMappings GetGroupMappings() const override;
	virtual QStringList GetMultiFactorMethods() const override;
	virtual QStringList GetMultiFactorContexts() const override;

	/**
		Domains of a text separated by commas, semicolons or white space, lower case, without a leading '@'.
	*/
	static QStringList ParseEmailDomains(const QString& text);

protected:
	virtual QByteArray GetDefaultProviderId() const = 0;
	virtual QString GetDefaultProviderName() const = 0;
	virtual QString GetDefaultScopes() const = 0;

	/**
		Keys of the provider if JwksUri is not set; empty to take them from the discovery document.
	*/
	virtual QString GetDefaultJwksUri() const;

private:
	I_ATTR(QByteArray, m_providerIdAttrPtr);
	I_TEXTATTR(m_providerNameAttrPtr);
	I_ATTR(QByteArray, m_clientIdAttrPtr);
	I_ATTR(QString, m_clientSecretAttrPtr);
	I_REF(iprm::ITextParam, m_clientIdParamCompPtr);
	I_REF(iprm::ITextParam, m_clientSecretParamCompPtr);
	I_ATTR(QString, m_scopesAttrPtr);
	I_ATTR(QString, m_jwksUriAttrPtr);
	I_ATTR(QString, m_endSessionEndpointAttrPtr);
	I_REF(iprm::ITextParam, m_clientCertificateParamCompPtr);
	I_REF(iprm::ITextParam, m_clientPrivateKeyParamCompPtr);
};


} // namespace imtauth


