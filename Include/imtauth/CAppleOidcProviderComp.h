// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ImtCore includes
#include <imtauth/CExternalOidcProviderCompBase.h>


namespace imtauth
{


/**
	"Sign in with Apple" (OpenID Connect). ClientId is the Services ID.
	The client secret is an ES256-signed JWT. With the Team ID, the Key ID and the private key
	(the .p8 file of the Sign in with Apple key) it is created here and renewed a day before it
	expires; otherwise a ClientSecret made by hand is used, valid for at most 6 months.
	A client secret set in ClientSecret or ClientSecretParam takes precedence.
	Apple posts the callback as a form (response_mode=form_post) when name or e-mail is requested.
*/
class CAppleOidcProviderComp: public CExternalOidcProviderCompBase
{
public:
	typedef CExternalOidcProviderCompBase BaseClass;

	I_BEGIN_COMPONENT(CAppleOidcProviderComp);
		I_ASSIGN(m_teamIdAttrPtr, "TeamId", "Team ID of the Apple developer account, signs the client secret", false, "");
		I_ASSIGN(m_keyIdAttrPtr, "KeyId", "Key ID of the Sign in with Apple key", false, "");
		I_ASSIGN(m_teamIdParamCompPtr, "TeamIdParam", "Team ID from the settings, used instead of TeamId if not empty", false, "TeamIdParam");
		I_ASSIGN(m_keyIdParamCompPtr, "KeyIdParam", "Key ID from the settings, used instead of KeyId if not empty", false, "KeyIdParam");
		I_ASSIGN(m_privateKeyParamCompPtr, "PrivateKeyParam", "Private key of the Sign in with Apple key (content of the .p8 file) from the settings", false, "PrivateKeyParam");
		I_ASSIGN(m_secretLifetimeAttrPtr, "ClientSecretLifetime", "Days a created client secret is valid, at most 180", true, 150);
	I_END_COMPONENT;

	/**
		Client secret JWT of Sign in with Apple (header \c alg ES256 and \c kid; claims \c iss, \c iat,
		\c exp, \c aud and \c sub). Empty if the key cannot be used.
	*/
	static QByteArray CreateClientSecret(
				const QByteArray& teamId,
				const QByteArray& keyId,
				const QByteArray& clientId,
				const QByteArray& privateKeyPem,
				qint64 issuedAt,
				qint64 lifetimeSeconds,
				QString* errorPtr = nullptr);

	// reimplemented (imtauth::IExternalOidcProvider)
	virtual QByteArray GetProviderType() const override;
	virtual QString GetAuthorizationEndpoint() const override;
	virtual QString GetTokenEndpoint() const override;
	virtual QString GetUserInfoEndpoint() const override;
	virtual QStringList GetIssuers() const override;
	virtual QByteArray GetClientSecret() const override;
	virtual QueryItems GetAuthorizationParams() const override;
	virtual QString GetSubjectClaim() const override;
	virtual bool IsOpenIdConnect() const override;
	virtual bool IsPkceSupported() const override;
	virtual bool IsEmailVerifiedByProvider() const override;

protected:
	// reimplemented (CExternalOidcProviderCompBase)
	virtual QByteArray GetDefaultProviderId() const override;
	virtual QString GetDefaultProviderName() const override;
	virtual QString GetDefaultScopes() const override;
	virtual QString GetDefaultJwksUri() const override;

private:
	QByteArray GetText(const iprm::ITextParam* paramPtr, const QByteArray& defaultValue) const;

private:
	I_ATTR(QByteArray, m_teamIdAttrPtr);
	I_ATTR(QByteArray, m_keyIdAttrPtr);
	I_REF(iprm::ITextParam, m_teamIdParamCompPtr);
	I_REF(iprm::ITextParam, m_keyIdParamCompPtr);
	I_REF(iprm::ITextParam, m_privateKeyParamCompPtr);
	I_ATTR(int, m_secretLifetimeAttrPtr);

	mutable QMutex m_secretMutex;
	mutable QByteArray m_secret;
	mutable QByteArray m_secretInputHash;
	mutable qint64 m_secretExpiresAt = 0;
};


} // namespace imtauth


