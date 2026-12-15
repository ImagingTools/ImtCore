// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CConfiguredOidcProvider.h>


// Qt includes
#include <QtCore/QJsonArray>

// ImtCore includes
#include <imtauth/CExternalOidcProviderCompBase.h>


namespace imtauth
{


// public methods

bool CConfiguredOidcProvider::SetConfiguration(const QJsonObject& configuration, QString* errorPtr)
{
	m_configuration = configuration;

	QString error;
	if (GetText("id").isEmpty()){
		error = QStringLiteral("A provider has no 'id'");
	}
	else if (GetText("issuer").isEmpty()){
		error = QStringLiteral("The provider '%1' has no 'issuer'").arg(GetText("id"));
	}
	else if (GetText("clientId").isEmpty()){
		error = QStringLiteral("The provider '%1' has no 'clientId'").arg(GetText("id"));
	}

	if (!error.isEmpty()){
		if (errorPtr != nullptr){
			*errorPtr = error;
		}

		return false;
	}

	return true;
}


// reimplemented (imtauth::IExternalOidcProvider)

QByteArray CConfiguredOidcProvider::GetProviderId() const
{
	return GetText("id").toUtf8();
}


QString CConfiguredOidcProvider::GetProviderName() const
{
	return GetText("name", GetText("id"));
}


QByteArray CConfiguredOidcProvider::GetProviderType() const
{
	return QByteArrayLiteral("Generic");
}


QString CConfiguredOidcProvider::GetAuthorizationEndpoint() const
{
	return GetText("authorizationEndpoint");
}


QString CConfiguredOidcProvider::GetTokenEndpoint() const
{
	return GetText("tokenEndpoint");
}


QString CConfiguredOidcProvider::GetUserInfoEndpoint() const
{
	return GetText("userInfoEndpoint");
}


QStringList CConfiguredOidcProvider::GetIssuers() const
{
	return QStringList() << GetText("issuer");
}


QByteArray CConfiguredOidcProvider::GetClientId() const
{
	return GetText("clientId").toUtf8();
}


QByteArray CConfiguredOidcProvider::GetClientSecret() const
{
	return GetText("clientSecret").toUtf8();
}


QString CConfiguredOidcProvider::GetScopes() const
{
	return GetText("scopes", QStringLiteral("openid email profile"));
}


IExternalOidcProvider::QueryItems CConfiguredOidcProvider::GetAuthorizationParams() const
{
	return QueryItems();
}


QString CConfiguredOidcProvider::GetSubjectClaim() const
{
	return GetText("subjectClaim", QStringLiteral("sub"));
}


bool CConfiguredOidcProvider::IsOpenIdConnect() const
{
	return true;
}


bool CConfiguredOidcProvider::IsPkceSupported() const
{
	return GetFlag("pkce", true);
}


bool CConfiguredOidcProvider::IsEmailVerifiedByProvider() const
{
	return GetFlag("emailVerifiedByProvider", false);
}


QString CConfiguredOidcProvider::GetJwksUri() const
{
	return GetText("jwksUri");
}


bool CConfiguredOidcProvider::IsDiscoveryEnabled() const
{
	return GetFlag("discovery", true);
}


QString CConfiguredOidcProvider::GetEndSessionEndpoint() const
{
	return GetText("endSessionEndpoint");
}


QStringList CConfiguredOidcProvider::GetEmailDomains() const
{
	return CExternalOidcProviderCompBase::ParseEmailDomains(GetTextList("emailDomains").join(QLatin1Char(',')));
}


bool CConfiguredOidcProvider::IsPasswordSignInDisabled() const
{
	return GetFlag("passwordSignInDisabled", false);
}


QString CConfiguredOidcProvider::GetGroupsClaim() const
{
	return GetText("groupsClaim");
}


IExternalOidcProvider::GroupMappings CConfiguredOidcProvider::GetGroupMappings() const
{
	GroupMappings retVal;

	const QJsonObject mappings = m_configuration.value(QStringLiteral("groupMappings")).toObject();
	for (auto mappingIter = mappings.constBegin(); mappingIter != mappings.constEnd(); ++mappingIter){
		const QString groupId = mappingIter.value().toString().trimmed();
		if (!mappingIter.key().isEmpty() && !groupId.isEmpty()){
			retVal.append(qMakePair(mappingIter.key(), groupId.toUtf8()));
		}
	}

	return retVal;
}


QStringList CConfiguredOidcProvider::GetMultiFactorMethods() const
{
	const QStringList methods = GetTextList("multiFactorMethods");

	return methods.isEmpty() ? QStringList() << QStringLiteral("mfa") : methods;
}


QStringList CConfiguredOidcProvider::GetMultiFactorContexts() const
{
	return GetTextList("multiFactorContexts");
}


// private methods

QString CConfiguredOidcProvider::GetText(const char* name, const QString& defaultValue) const
{
	const QString value = m_configuration.value(QLatin1String(name)).toString().trimmed();

	return value.isEmpty() ? defaultValue : value;
}


QStringList CConfiguredOidcProvider::GetTextList(const char* name) const
{
	QStringList retVal;

	const QJsonValue value = m_configuration.value(QLatin1String(name));
	if (value.isArray()){
		for (const QJsonValue& item : value.toArray()){
			const QString text = item.toString().trimmed();
			if (!text.isEmpty()){
				retVal.append(text);
			}
		}
	}
	else if (value.isString() && !value.toString().trimmed().isEmpty()){
		retVal.append(value.toString().trimmed());
	}

	return retVal;
}


bool CConfiguredOidcProvider::GetFlag(const char* name, bool defaultValue) const
{
	const QJsonValue value = m_configuration.value(QLatin1String(name));

	return value.isBool() ? value.toBool() : defaultValue;
}


} // namespace imtauth


