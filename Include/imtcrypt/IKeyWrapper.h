// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtcrypt
{


/**
	Encryption of data keys with a master key (key encryption key) that the caller never sees.
	Implementations may keep the master key in memory (CMasterKeyWrapperComp) or in a device or service that does
	the wrapping itself (TPM, HSM, Vault).

	\ingroup Cryptography
*/
class IKeyWrapper: virtual public istd::IPolymorphic
{
public:
	enum KeyState
	{
		KS_AVAILABLE,
		/// There is no master key yet; CreateKey() may create one
		KS_MISSING,
		/// The master key cannot be used; nothing must be encrypted or a new key created
		KS_FAILED
	};

	virtual KeyState GetKeyState(QString* errorMessagePtr = nullptr) const = 0;

	/**
		Create the master key.
		\return False if one exists already or it cannot be created.
	*/
	virtual bool CreateKey(QString& errorMessage) = 0;

	/**
		Identifier of the current master key, stored beside wrapped keys to detect another master key.
		Reveals nothing about the key. Empty if the key is not available.
	*/
	virtual QByteArray GetKeyId() const = 0;

	/**
		\param context	Bound to the result, e.g. the name of the secret: a wrapped key moved elsewhere does not unwrap.
	*/
	virtual bool WrapKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const = 0;
	virtual bool UnwrapKey(const QByteArray& wrappedKey, const QByteArray& context, QByteArray& key) const = 0;
};


} // namespace imtcrypt


