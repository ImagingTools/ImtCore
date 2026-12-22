// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


namespace imtcrypt
{


/**
	AES-256-GCM encryption of small secrets at rest (for example the secrets of one-time passwords).
	The result is a version byte, a random 12-byte nonce, the cipher text and the 16-byte tag. The associated data
	(for example the ID of the owner) is authenticated, so a value moved to another owner does not decrypt.

	\ingroup Cryptography
*/
class CAuthenticatedEncryption
{
public:
	enum
	{
		KEY_SIZE = 32,
		NONCE_SIZE = 12,
		TAG_SIZE = 16
	};

	/**
		\return Empty on a wrong key size or an error.
	*/
	static QByteArray Encrypt(const QByteArray& key, const QByteArray& plainText, const QByteArray& associatedData);

	/**
		\return False on a wrong key, a changed value or changed associated data.
	*/
	static bool Decrypt(const QByteArray& key, const QByteArray& encrypted, const QByteArray& associatedData, QByteArray& plainText);

	/**
		New random key of KEY_SIZE bytes.
		\return Empty if no random bytes are available.
	*/
	static QByteArray GenerateKey();
};


} // namespace imtcrypt


