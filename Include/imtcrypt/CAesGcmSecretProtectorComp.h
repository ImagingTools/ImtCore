// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtcrypt/ISecretProtector.h>
#include <imtcrypt/ISecretStore.h>


namespace imtcrypt
{


/**
	Authenticated AES-256-GCM protection of secrets stored in a database.
	The 32-byte key is configured as a Base64 value in the component composition. The environment variable is a fallback.
	With neither of them the key is a random one from the secret store, created with the first protected secret.
	Output layout: version byte | 12-byte nonce | ciphertext | 16-byte tag.
*/
class CAesGcmSecretProtectorComp: public icomp::CComponentBase, virtual public ISecretProtector
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CAesGcmSecretProtectorComp);
		I_REGISTER_INTERFACE(ISecretProtector);
		I_ASSIGN(m_keyAttrPtr, "Key", "Base64-encoded 256-bit key", false, "");
		I_ASSIGN(m_keyEnvironmentVariableAttrPtr, "KeyEnvironmentVariable", "Environment variable used when Key is empty", false, "IMT_SECRET_KEY");
		I_ASSIGN(m_secretStoreCompPtr, "SecretStore", "Store of the key, used when neither Key nor the environment variable is set", false, "SecretStore");
		I_ASSIGN(m_storedKeyNameAttrPtr, "StoredKeyName", "Name of the key in the secret store", true, "protector/key");
	I_END_COMPONENT;

	// reimplemented (ISecretProtector)
	virtual bool Protect(const QByteArray& secret, QByteArray& protectedSecret) const override;
	virtual bool Unprotect(const QByteArray& protectedSecret, QByteArray& secret) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	QByteArray GetKey(bool isCreationAllowed) const;

private:
	mutable QMutex m_keyMutex;
	mutable QByteArray m_key;
	bool m_isKeyConfigured = false;

	I_ATTR(QByteArray, m_keyAttrPtr);
	I_ATTR(QByteArray, m_keyEnvironmentVariableAttrPtr);
	I_REF(ISecretStore, m_secretStoreCompPtr);
	I_ATTR(QByteArray, m_storedKeyNameAttrPtr);
};


} // namespace imtcrypt


