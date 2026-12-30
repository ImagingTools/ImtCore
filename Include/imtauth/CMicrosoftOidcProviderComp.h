// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/CExternalOidcProviderCompBase.h>


namespace imtauth
{


/**
	Microsoft Entra ID (work and school accounts of Microsoft 365, Azure AD; Microsoft identity platform v2.0).

	TenantId is the directory (tenant) ID, a GUID: only the accounts of that tenant sign in. "organizations" or
	"common" let the accounts of several tenants sign in; then AllowedTenantIds names them, no other tenant is
	accepted, and none at all without the list. The endpoints and keys follow from the tenant, no discovery is needed.

	The account is identified by the tenant and the object ID ('tid' and 'oid'), immutable and the same in every
	application of the tenant, so Microsoft Graph finds it (see CMicrosoftGraphDirectoryComp). The e-mail of an
	account is verified only if the token says its domain is verified ('xms_edov', an optional claim).
	The server authenticates with the client secret or, with ClientCertificateParam and ClientPrivateKeyParam,
	with a certificate (private_key_jwt).
*/
class CMicrosoftOidcProviderComp: public CExternalOidcProviderCompBase
{
public:
	typedef CExternalOidcProviderCompBase BaseClass;

	I_BEGIN_COMPONENT(CMicrosoftOidcProviderComp);
		I_ASSIGN(m_tenantIdAttrPtr, "TenantId", "Directory (tenant) ID, or 'organizations' or 'common' for the tenants of AllowedTenantIds", false, "");
		I_ASSIGN(m_tenantIdParamCompPtr, "TenantIdParam", "Tenant ID from the settings, used instead of TenantId if not empty", false, "TenantIdParam");
		I_ASSIGN_MULTI_0(m_allowedTenantIdsAttrPtr, "AllowedTenantIds", "Tenants whose accounts may sign in with 'organizations' or 'common'", false);
		I_ASSIGN(m_allowedTenantIdsParamCompPtr, "AllowedTenantIdsParam", "Allowed tenants from the settings, separated by commas or spaces, used instead of AllowedTenantIds if not empty", false, "AllowedTenantIdsParam");
		I_ASSIGN(m_authorityAttrPtr, "Authority", "Sign-in host of the Microsoft cloud, e.g. https://login.microsoftonline.us for US Government", true, "https://login.microsoftonline.com");
	I_END_COMPONENT;

	/**
		Tenant of the personal Microsoft accounts.
	*/
	static const QString s_personalAccountsTenantId;

	/**
		True for a tenant ID (a GUID).
	*/
	static bool IsTenantId(const QString& tenant);

	/**
		True for "organizations", "common" and "consumers", which sign in the accounts of several tenants.
	*/
	static bool IsMultiTenant(const QString& tenant);

	/**
		URL of an endpoint of the tenant, e.g. "oauth2/v2.0/token"; empty for an unusable tenant.
	*/
	static QString CreateEndpoint(const QString& authority, const QString& tenant, const QString& path);

	/**
		Issuer of the tokens of the tenant; for several tenants with the placeholder "{tenantid}". Empty for an unusable tenant.
	*/
	static QString CreateIssuer(const QString& authority, const QString& tenant);

	/**
		Tenants whose accounts are accepted: the tenant itself, or the allowed ones for several tenants (lower case).
	*/
	static QStringList CreateTenantIds(const QString& tenant, const QStringList& allowedTenantIds);

	// reimplemented (imtauth::IExternalOidcProvider)
	virtual QByteArray GetProviderType() const override;
	virtual QString GetAuthorizationEndpoint() const override;
	virtual QString GetTokenEndpoint() const override;
	virtual QString GetUserInfoEndpoint() const override;
	virtual QStringList GetIssuers() const override;
	virtual QStringList GetTenantIds() const override;
	virtual QString GetSubjectClaim() const override;
	virtual bool IsOpenIdConnect() const override;
	virtual bool IsPkceSupported() const override;
	virtual bool IsEmailVerifiedByProvider() const override;
	virtual QString GetEndSessionEndpoint() const override;

protected:
	// reimplemented (CExternalOidcProviderCompBase)
	virtual QByteArray GetDefaultProviderId() const override;
	virtual QString GetDefaultProviderName() const override;
	virtual QString GetDefaultScopes() const override;
	virtual QString GetDefaultJwksUri() const override;

private:
	QString GetTenant() const;
	QString GetAuthority() const;

private:
	I_ATTR(QString, m_tenantIdAttrPtr);
	I_REF(iprm::ITextParam, m_tenantIdParamCompPtr);
	I_MULTIATTR(QString, m_allowedTenantIdsAttrPtr);
	I_REF(iprm::ITextParam, m_allowedTenantIdsParamCompPtr);
	I_ATTR(QString, m_authorityAttrPtr);
};


} // namespace imtauth


