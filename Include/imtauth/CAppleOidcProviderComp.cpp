// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CAppleOidcProviderComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QJsonObject>
#include <QtCore/QMutexLocker>

// ImtCore includes
#include <imtcrypt/CJsonWebSignature.h>


namespace imtauth
{


// Apple accepts client secrets valid for at most 6 months.
constexpr qint64 s_maxSecretLifetime	= 15777000;
constexpr qint64 s_secretRenewalMargin	= 86400;


// public methods

QByteArray CAppleOidcProviderComp::CreateClientSecret(
			const QByteArray& teamId,
			const QByteArray& keyId,
			const QByteArray& clientId,
			const QByteArray& privateKeyPem,
			qint64 issuedAt,
			qint64 lifetimeSeconds,
			QString* errorPtr)
{
	if (teamId.isEmpty() || keyId.isEmpty() || clientId.isEmpty() || privateKeyPem.isEmpty()){
		if (errorPtr != nullptr){
			*errorPtr = QStringLiteral("Team ID, Key ID, client ID and private key are needed");
		}

		return QByteArray();
	}

	QJsonObject header;
	header.insert(QStringLiteral("alg"), QStringLiteral("ES256"));
	header.insert(QStringLiteral("kid"), QString::fromUtf8(keyId));

	QJsonObject payload;
	payload.insert(QStringLiteral("iss"), QString::fromUtf8(teamId));
	payload.insert(QStringLiteral("iat"), issuedAt);
	payload.insert(QStringLiteral("exp"), issuedAt + qBound<qint64>(60, lifetimeSeconds, s_maxSecretLifetime));
	payload.insert(QStringLiteral("aud"), QStringLiteral("https://appleid.apple.com"));
	payload.insert(QStringLiteral("sub"), QString::fromUtf8(clientId));

	return imtcrypt::CJsonWebSignature::Sign(header, payload, privateKeyPem, errorPtr);
}


// reimplemented (imtauth::IExternalOidcProvider)

QByteArray CAppleOidcProviderComp::GetProviderType() const
{
	return QByteArrayLiteral("Apple");
}


QString CAppleOidcProviderComp::GetAuthorizationEndpoint() const
{
	return QStringLiteral("https://appleid.apple.com/auth/authorize");
}


QString CAppleOidcProviderComp::GetTokenEndpoint() const
{
	return QStringLiteral("https://appleid.apple.com/auth/token");
}


QString CAppleOidcProviderComp::GetUserInfoEndpoint() const
{
	// Apple has no user info endpoint, the claims are in the ID token.
	return QString();
}


QStringList CAppleOidcProviderComp::GetIssuers() const
{
	return QStringList() << QStringLiteral("https://appleid.apple.com");
}


QByteArray CAppleOidcProviderComp::GetClientSecret() const
{
	const QByteArray configuredSecret = BaseClass::GetClientSecret();
	if (!configuredSecret.isEmpty()){
		return configuredSecret;
	}

	const QByteArray teamId = GetText(m_teamIdParamCompPtr.GetPtr(), m_teamIdAttrPtr.IsValid() ? *m_teamIdAttrPtr : QByteArray());
	const QByteArray keyId = GetText(m_keyIdParamCompPtr.GetPtr(), m_keyIdAttrPtr.IsValid() ? *m_keyIdAttrPtr : QByteArray());
	const QByteArray privateKey = GetText(m_privateKeyParamCompPtr.GetPtr(), QByteArray());
	const QByteArray clientId = GetClientId();
	if (teamId.isEmpty() || keyId.isEmpty() || privateKey.isEmpty() || clientId.isEmpty()){
		return QByteArray();
	}

	// The secret is created again when a setting changes, the key is not kept.
	QCryptographicHash hash(QCryptographicHash::Sha256);
	hash.addData(teamId);
	hash.addData(QByteArrayView("\n"));
	hash.addData(keyId);
	hash.addData(QByteArrayView("\n"));
	hash.addData(clientId);
	hash.addData(QByteArrayView("\n"));
	hash.addData(privateKey);
	const QByteArray inputHash = hash.result();

	const qint64 now = QDateTime::currentSecsSinceEpoch();

	QMutexLocker lock(&m_secretMutex);

	if (!m_secret.isEmpty() && m_secretInputHash == inputHash && now < m_secretExpiresAt - s_secretRenewalMargin){
		return m_secret;
	}

	const qint64 lifetime = qBound<qint64>(2 * s_secretRenewalMargin, qint64(*m_secretLifetimeAttrPtr) * 86400, s_maxSecretLifetime);

	QString errorMessage;
	const QByteArray secret = CreateClientSecret(teamId, keyId, clientId, privateKey, now, lifetime, &errorMessage);
	if (secret.isEmpty()){
		SendErrorMessage(0, QStringLiteral("Client secret for Sign in with Apple could not be created: %1").arg(errorMessage));

		m_secret.clear();
		m_secretInputHash.clear();
		m_secretExpiresAt = 0;

		return QByteArray();
	}

	m_secret = secret;
	m_secretInputHash = inputHash;
	m_secretExpiresAt = now + lifetime;

	return m_secret;
}


IExternalOidcProvider::QueryItems CAppleOidcProviderComp::GetAuthorizationParams() const
{
	QueryItems retVal;
	retVal.append(qMakePair(QStringLiteral("response_mode"), QStringLiteral("form_post")));

	return retVal;
}


QString CAppleOidcProviderComp::GetSubjectClaim() const
{
	return QStringLiteral("sub");
}


bool CAppleOidcProviderComp::IsOpenIdConnect() const
{
	return true;
}


bool CAppleOidcProviderComp::IsPkceSupported() const
{
	return false;
}


bool CAppleOidcProviderComp::IsEmailVerifiedByProvider() const
{
	return false;
}


// protected methods

// reimplemented (CExternalOidcProviderCompBase)

QByteArray CAppleOidcProviderComp::GetDefaultProviderId() const
{
	return QByteArrayLiteral("apple");
}


QString CAppleOidcProviderComp::GetDefaultProviderName() const
{
	return QStringLiteral("Apple");
}


QString CAppleOidcProviderComp::GetDefaultScopes() const
{
	return QStringLiteral("openid email name");
}


QString CAppleOidcProviderComp::GetDefaultJwksUri() const
{
	return QStringLiteral("https://appleid.apple.com/auth/keys");
}


// private methods

QByteArray CAppleOidcProviderComp::GetText(const iprm::ITextParam* paramPtr, const QByteArray& defaultValue) const
{
	if (paramPtr != nullptr){
		const QString text = paramPtr->GetText().trimmed();
		if (!text.isEmpty()){
			return text.toUtf8();
		}
	}

	return defaultValue.trimmed();
}


} // namespace imtauth


