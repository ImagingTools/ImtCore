// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CExternalOidcProviderCompBase.h>


// Qt includes
#include <QtCore/QRegularExpression>


namespace imtauth
{


// public methods

// reimplemented (imtauth::IExternalOidcProvider)

QByteArray CExternalOidcProviderCompBase::GetProviderId() const
{
	if (m_providerIdAttrPtr.IsValid() && !(*m_providerIdAttrPtr).isEmpty()){
		return *m_providerIdAttrPtr;
	}

	return GetDefaultProviderId();
}


QString CExternalOidcProviderCompBase::GetProviderName() const
{
	if (m_providerNameAttrPtr.IsValid() && !(*m_providerNameAttrPtr).isEmpty()){
		return *m_providerNameAttrPtr;
	}

	return GetDefaultProviderName();
}


QByteArray CExternalOidcProviderCompBase::GetClientId() const
{
	if (m_clientIdParamCompPtr.IsValid()){
		const QString clientId = m_clientIdParamCompPtr->GetText().trimmed();
		if (!clientId.isEmpty()){
			return clientId.toUtf8();
		}
	}

	return m_clientIdAttrPtr.IsValid() ? *m_clientIdAttrPtr : QByteArray();
}


QByteArray CExternalOidcProviderCompBase::GetClientSecret() const
{
	if (m_clientSecretParamCompPtr.IsValid()){
		const QString clientSecret = m_clientSecretParamCompPtr->GetText().trimmed();
		if (!clientSecret.isEmpty()){
			return clientSecret.toUtf8();
		}
	}

	return m_clientSecretAttrPtr.IsValid() ? (*m_clientSecretAttrPtr).toUtf8() : QByteArray();
}


QStringList CExternalOidcProviderCompBase::GetTenantIds() const
{
	return QStringList();
}


QByteArray CExternalOidcProviderCompBase::GetClientCertificate() const
{
	return m_clientCertificateParamCompPtr.IsValid() ? m_clientCertificateParamCompPtr->GetText().trimmed().toUtf8() : QByteArray();
}


QByteArray CExternalOidcProviderCompBase::GetClientPrivateKey() const
{
	return m_clientPrivateKeyParamCompPtr.IsValid() ? m_clientPrivateKeyParamCompPtr->GetText().trimmed().toUtf8() : QByteArray();
}


QString CExternalOidcProviderCompBase::GetScopes() const
{
	if (m_scopesAttrPtr.IsValid() && !(*m_scopesAttrPtr).isEmpty()){
		return *m_scopesAttrPtr;
	}

	return GetDefaultScopes();
}


IExternalOidcProvider::QueryItems CExternalOidcProviderCompBase::GetAuthorizationParams() const
{
	return QueryItems();
}


QString CExternalOidcProviderCompBase::GetJwksUri() const
{
	if (m_jwksUriAttrPtr.IsValid() && !(*m_jwksUriAttrPtr).isEmpty()){
		return *m_jwksUriAttrPtr;
	}

	return GetDefaultJwksUri();
}


bool CExternalOidcProviderCompBase::IsDiscoveryEnabled() const
{
	return false;
}


QString CExternalOidcProviderCompBase::GetEndSessionEndpoint() const
{
	return m_endSessionEndpointAttrPtr.IsValid() ? *m_endSessionEndpointAttrPtr : QString();
}


QStringList CExternalOidcProviderCompBase::GetEmailDomains() const
{
	if (m_emailDomainsParamCompPtr.IsValid()){
		const QStringList domains = ParseEmailDomains(m_emailDomainsParamCompPtr->GetText());
		if (!domains.isEmpty()){
			return domains;
		}
	}

	QStringList retVal;
	for (int i = 0; i < m_emailDomainsAttrPtr.GetCount(); ++i){
		retVal.append(ParseEmailDomains(m_emailDomainsAttrPtr[i]));
	}

	return retVal;
}


bool CExternalOidcProviderCompBase::IsPasswordSignInDisabled() const
{
	return *m_isPasswordSignInDisabledAttrPtr;
}


QString CExternalOidcProviderCompBase::GetGroupsClaim() const
{
	return m_groupsClaimAttrPtr.IsValid() ? (*m_groupsClaimAttrPtr).trimmed() : QString();
}


IExternalOidcProvider::GroupMappings CExternalOidcProviderCompBase::GetGroupMappings() const
{
	GroupMappings retVal;

	const int count = qMin(m_externalGroupsAttrPtr.GetCount(), m_internalGroupIdsAttrPtr.GetCount());
	for (int i = 0; i < count; ++i){
		retVal.append(qMakePair(m_externalGroupsAttrPtr[i], m_internalGroupIdsAttrPtr[i]));
	}

	return retVal;
}


QStringList CExternalOidcProviderCompBase::GetMultiFactorMethods() const
{
	QStringList retVal;
	for (int i = 0; i < m_multiFactorMethodsAttrPtr.GetCount(); ++i){
		retVal.append(m_multiFactorMethodsAttrPtr[i]);
	}

	if (retVal.isEmpty()){
		retVal.append(QStringLiteral("mfa"));
	}

	return retVal;
}


QStringList CExternalOidcProviderCompBase::GetMultiFactorContexts() const
{
	QStringList retVal;
	for (int i = 0; i < m_multiFactorContextsAttrPtr.GetCount(); ++i){
		retVal.append(m_multiFactorContextsAttrPtr[i]);
	}

	return retVal;
}


// public static methods

QStringList CExternalOidcProviderCompBase::ParseEmailDomains(const QString& text)
{
	static const QRegularExpression s_separators(QStringLiteral("[,;\\s]+"));

	QStringList retVal;
	const QStringList parts = text.split(s_separators, Qt::SkipEmptyParts);
	for (QString domain : parts){
		if (domain.startsWith(QLatin1Char('@'))){
			domain.remove(0, 1);
		}

		domain = domain.toLower();
		if (!domain.isEmpty() && !retVal.contains(domain)){
			retVal.append(domain);
		}
	}

	return retVal;
}


// protected methods

QString CExternalOidcProviderCompBase::GetDefaultJwksUri() const
{
	return QString();
}


} // namespace imtauth


