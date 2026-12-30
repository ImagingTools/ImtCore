// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CMicrosoftOidcProviderComp.h>


// Qt includes
#include <QtCore/QRegularExpression>


namespace imtauth
{


const QString CMicrosoftOidcProviderComp::s_personalAccountsTenantId = QStringLiteral("9188040d-6c67-4c5b-b112-36a304b66dad");


// public static methods

bool CMicrosoftOidcProviderComp::IsTenantId(const QString& tenant)
{
	static const QRegularExpression s_guid(QStringLiteral("^[0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12}$"));

	return s_guid.match(tenant).hasMatch();
}


bool CMicrosoftOidcProviderComp::IsMultiTenant(const QString& tenant)
{
	const QString name = tenant.toLower();

	return name == QStringLiteral("organizations") || name == QStringLiteral("common") || name == QStringLiteral("consumers");
}


QString CMicrosoftOidcProviderComp::CreateEndpoint(const QString& authority, const QString& tenant, const QString& path)
{
	if (authority.isEmpty() || (!IsTenantId(tenant) && !IsMultiTenant(tenant))){
		return QString();
	}

	return authority + QLatin1Char('/') + tenant.toLower() + QLatin1Char('/') + path;
}


QString CMicrosoftOidcProviderComp::CreateIssuer(const QString& authority, const QString& tenant)
{
	if (authority.isEmpty()){
		return QString();
	}

	if (IsTenantId(tenant)){
		return authority + QLatin1Char('/') + tenant.toLower() + QStringLiteral("/v2.0");
	}

	if (IsMultiTenant(tenant)){
		return authority + QStringLiteral("/{tenantid}/v2.0");
	}

	return QString();
}


QStringList CMicrosoftOidcProviderComp::CreateTenantIds(const QString& tenant, const QStringList& allowedTenantIds)
{
	QStringList retVal;

	if (IsTenantId(tenant)){
		retVal.append(tenant.toLower());
	}
	else if (tenant.toLower() == QStringLiteral("consumers")){
		retVal.append(s_personalAccountsTenantId);
	}
	else if (IsMultiTenant(tenant)){
		for (const QString& allowedTenantId : allowedTenantIds){
			const QString tenantId = allowedTenantId.trimmed().toLower();
			if (IsTenantId(tenantId) && !retVal.contains(tenantId)){
				retVal.append(tenantId);
			}
		}
	}

	return retVal;
}


// reimplemented (imtauth::IExternalOidcProvider)

QByteArray CMicrosoftOidcProviderComp::GetProviderType() const
{
	return QByteArrayLiteral("Microsoft");
}


QString CMicrosoftOidcProviderComp::GetAuthorizationEndpoint() const
{
	return CreateEndpoint(GetAuthority(), GetTenant(), QStringLiteral("oauth2/v2.0/authorize"));
}


QString CMicrosoftOidcProviderComp::GetTokenEndpoint() const
{
	return CreateEndpoint(GetAuthority(), GetTenant(), QStringLiteral("oauth2/v2.0/token"));
}


QString CMicrosoftOidcProviderComp::GetUserInfoEndpoint() const
{
	// The user info endpoint of Entra ID needs a Microsoft Graph token and knows less than the ID token
	return QString();
}


QStringList CMicrosoftOidcProviderComp::GetIssuers() const
{
	const QString issuer = CreateIssuer(GetAuthority(), GetTenant());

	return issuer.isEmpty() ? QStringList() : QStringList() << issuer;
}


QStringList CMicrosoftOidcProviderComp::GetTenantIds() const
{
	QStringList allowedTenantIds;
	if (m_allowedTenantIdsParamCompPtr.IsValid()){
		allowedTenantIds = ParseEmailDomains(m_allowedTenantIdsParamCompPtr->GetText());
	}

	if (allowedTenantIds.isEmpty()){
		for (int i = 0; i < m_allowedTenantIdsAttrPtr.GetCount(); ++i){
			allowedTenantIds.append(ParseEmailDomains(m_allowedTenantIdsAttrPtr[i]));
		}
	}

	return CreateTenantIds(GetTenant(), allowedTenantIds);
}


QString CMicrosoftOidcProviderComp::GetSubjectClaim() const
{
	return QStringLiteral("tid oid");
}


bool CMicrosoftOidcProviderComp::IsOpenIdConnect() const
{
	return true;
}


bool CMicrosoftOidcProviderComp::IsPkceSupported() const
{
	return true;
}


bool CMicrosoftOidcProviderComp::IsEmailVerifiedByProvider() const
{
	// An administrator can give an account any e-mail; only 'xms_edov' says that its domain is verified
	return false;
}


QString CMicrosoftOidcProviderComp::GetEndSessionEndpoint() const
{
	const QString endSessionEndpoint = BaseClass::GetEndSessionEndpoint();
	if (!endSessionEndpoint.isEmpty()){
		return endSessionEndpoint;
	}

	return CreateEndpoint(GetAuthority(), GetTenant(), QStringLiteral("oauth2/v2.0/logout"));
}


// protected methods

// reimplemented (CExternalOidcProviderCompBase)

QByteArray CMicrosoftOidcProviderComp::GetDefaultProviderId() const
{
	return QByteArrayLiteral("microsoft");
}


QString CMicrosoftOidcProviderComp::GetDefaultProviderName() const
{
	return QStringLiteral("Microsoft");
}


QString CMicrosoftOidcProviderComp::GetDefaultScopes() const
{
	return QStringLiteral("openid profile email");
}


QString CMicrosoftOidcProviderComp::GetDefaultJwksUri() const
{
	return CreateEndpoint(GetAuthority(), GetTenant(), QStringLiteral("discovery/v2.0/keys"));
}


// private methods

QString CMicrosoftOidcProviderComp::GetTenant() const
{
	if (m_tenantIdParamCompPtr.IsValid()){
		const QString tenant = m_tenantIdParamCompPtr->GetText().trimmed();
		if (!tenant.isEmpty()){
			return tenant;
		}
	}

	return m_tenantIdAttrPtr.IsValid() ? (*m_tenantIdAttrPtr).trimmed() : QString();
}


QString CMicrosoftOidcProviderComp::GetAuthority() const
{
	QString authority = (*m_authorityAttrPtr).trimmed();
	while (authority.endsWith(QLatin1Char('/'))){
		authority.chop(1);
	}

	return authority;
}


} // namespace imtauth


