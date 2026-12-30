// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CJsonOidcProviderListComp.h>


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QMutexLocker>
#include <QtCore/QSet>

// ImtCore includes
#include <imtauth/CConfiguredOidcProvider.h>


namespace imtauth
{


// public methods

// reimplemented (imtauth::IExternalOidcProviderList)

IExternalOidcProviderList::Providers CJsonOidcProviderListComp::GetProviders() const
{
	const QString text = GetConfigurationText();

	QMutexLocker locker(&m_mutex);

	// Parsed once per text: the providers keep their discovery and key caches in the controller by ID
	if (text == m_parsedText){
		return m_providers;
	}

	m_parsedText = text;
	m_providers.clear();

	if (text.isEmpty()){
		return m_providers;
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(text.toUtf8(), &parseError);
	if (!document.isArray()){
		SendErrorMessage(0, QStringLiteral("The OpenID Connect provider list is not a JSON array: %1").arg(parseError.errorString()));

		return m_providers;
	}

	QSet<QByteArray> providerIds;
	const QJsonArray entries = document.array();
	for (const QJsonValue& entry : entries){
		CConfiguredOidcProvider* providerPtr = new CConfiguredOidcProvider;
		IExternalOidcProviderSharedPtr sharedProviderPtr(providerPtr);

		QString error;
		if (!entry.isObject() || !providerPtr->SetConfiguration(entry.toObject(), &error)){
			SendErrorMessage(0, QStringLiteral("An OpenID Connect provider of the list is left out: %1").arg(error.isEmpty() ? QStringLiteral("not a JSON object") : error));

			continue;
		}

		if (providerIds.contains(providerPtr->GetProviderId())){
			SendErrorMessage(0, QStringLiteral("The OpenID Connect provider '%1' is listed twice, the second entry is left out").arg(QString::fromUtf8(providerPtr->GetProviderId())));

			continue;
		}

		providerIds.insert(providerPtr->GetProviderId());
		m_providers.append(sharedProviderPtr);
	}

	return m_providers;
}


// private methods

QString CJsonOidcProviderListComp::GetConfigurationText() const
{
	if (m_configurationParamCompPtr.IsValid()){
		const QString text = m_configurationParamCompPtr->GetText().trimmed();
		if (!text.isEmpty()){
			return text;
		}
	}

	return m_configurationAttrPtr.IsValid() ? (*m_configurationAttrPtr).trimmed() : QString();
}


} // namespace imtauth


