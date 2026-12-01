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
	Place where the master key of an application is kept, protected by the operating system
	(Windows DPAPI, macOS Keychain, systemd credentials) or as a key file.
	The master key is 32 random bytes; it encrypts the keys of the stored secrets.

	\ingroup Cryptography
*/
class IMasterKeySource: virtual public istd::IPolymorphic
{
public:
	enum
	{
		KEY_SIZE = 32
	};

	enum KeyState
	{
		/// The key was read
		KS_AVAILABLE,
		/// The place was read and holds no key: a new one may be created
		KS_MISSING,
		/// The key cannot be read or is damaged: a new key must not be created, the old secrets would be lost
		KS_FAILED
	};

	virtual KeyState LoadMasterKey(QByteArray& key, QString& errorMessage) const = 0;

	/**
		Create a new random key.
		\return False if a key exists already or the place cannot be written.
	*/
	virtual bool CreateMasterKey(QByteArray& key, QString& errorMessage) = 0;

	/**
		Keep a given key, e.g. one restored from a recovery file.
		\return False if a key exists already or the place cannot be written.
	*/
	virtual bool StoreMasterKey(const QByteArray& key, QString& errorMessage) = 0;

	/**
		Replace the existing key in one step (rotation); the old key is gone afterwards.
		\return False if there is no key, the place cannot be written or does not allow it.
	*/
	virtual bool ReplaceMasterKey(const QByteArray& key, QString& errorMessage) = 0;

	/**
		How the key is protected, for logs and status pages, e.g. "Windows DPAPI".
	*/
	virtual QString GetProtectionName() const = 0;
};


} // namespace imtcrypt


