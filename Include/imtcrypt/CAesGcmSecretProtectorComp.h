// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtcrypt/ISecretProtector.h>


namespace imtcrypt
{


/**
	Authenticated AES-256-GCM protection of secrets stored in a database.
	The 32-byte key is configured as a Base64 value in the component composition. The environment variable is a fallback.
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
	I_END_COMPONENT;

	// reimplemented (ISecretProtector)
	virtual bool Protect(const QByteArray& secret, QByteArray& protectedSecret) const override;
	virtual bool Unprotect(const QByteArray& protectedSecret, QByteArray& secret) const override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;

private:
	QByteArray m_key;

	I_ATTR(QByteArray, m_keyAttrPtr);
	I_ATTR(QByteArray, m_keyEnvironmentVariableAttrPtr);
};


} // namespace imtcrypt


