// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtauth/IExternalOidcProvider.h>


namespace imtauth
{


/**
	OpenID Connect provider described by a JSON object of the provider list setting (see Docs/Security/ExternalLogin.md).
	Endpoints and keys that are not given are read from the discovery document of the issuer. With "type": "microsoft"
	the object describes a Microsoft Entra ID tenant ("tenantId", "allowedTenantIds", "authority"), as
	CMicrosoftOidcProviderComp does.
	\ingroup Authorization
*/
class CConfiguredOidcProvider: virtual public IExternalOidcProvider
{
public:
	/**
		\return false if the object lacks the ID, the issuer or the client ID.
	*/
	bool SetConfiguration(const QJsonObject& configuration, QString* errorPtr = nullptr);

	// reimplemented (imtauth::IExternalOidcProvider)
	virtual QByteArray GetProviderId() const override;
	virtual QString GetProviderName() const override;
	virtual QByteArray GetProviderType() const override;
	virtual QString GetAuthorizationEndpoint() const override;
	virtual QString GetTokenEndpoint() const override;
	virtual QString GetUserInfoEndpoint() const override;
	virtual QStringList GetIssuers() const override;
	virtual QByteArray GetClientId() const override;
	virtual QByteArray GetClientSecret() const override;
	virtual QStringList GetTenantIds() const override;
	virtual QByteArray GetClientCertificate() const override;
	virtual QByteArray GetClientPrivateKey() const override;
	virtual QString GetScopes() const override;
	virtual QueryItems GetAuthorizationParams() const override;
	virtual QString GetSubjectClaim() const override;
	virtual bool IsOpenIdConnect() const override;
	virtual bool IsPkceSupported() const override;
	virtual bool IsEmailVerifiedByProvider() const override;
	virtual QString GetJwksUri() const override;
	virtual bool IsDiscoveryEnabled() const override;
	virtual QString GetEndSessionEndpoint() const override;
	virtual QStringList GetEmailDomains() const override;
	virtual bool IsPasswordSignInDisabled() const override;
	virtual QString GetGroupsClaim() const override;
	virtual GroupMappings GetGroupMappings() const override;
	virtual QStringList GetMultiFactorMethods() const override;
	virtual QStringList GetMultiFactorContexts() const override;

private:
	/**
		True for a Microsoft Entra ID tenant ("type": "microsoft"): endpoints, issuer and keys follow from the tenant.
	*/
	bool IsMicrosoft() const;
	QString GetMicrosoftTenant() const;
	QString GetMicrosoftAuthority() const;

	QString GetText(const char* name, const QString& defaultValue = QString()) const;
	QStringList GetTextList(const char* name) const;
	bool GetFlag(const char* name, bool defaultValue) const;

private:
	QJsonObject m_configuration;
};


} // namespace imtauth


