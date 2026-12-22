// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>


namespace imtcrypt
{


/**
	Recovery file of a master key: the key encrypted with AES-256-GCM under a key derived from a passphrase with
	scrypt (memory-hard, slow to guess). The file also holds the ID of the key, so a wrong key is never restored.

	A master key protected by DPAPI, a TPM or the Keychain cannot be moved to another machine; the recovery file
	is the way to restore the secrets after the loss of the machine. Keep it offline, apart from the passphrase.

	\ingroup Cryptography
*/
class CMasterKeyRecovery
{
public:
	enum
	{
		MIN_PASSPHRASE_LENGTH = 12,
		/// scrypt cost N = 2^17 (128 MiB of memory with r = 8)
		DEFAULT_COST_LOG2 = 17
	};

	/**
		\param costLog2	scrypt cost as power of two; 14 to 20.
		\return The JSON document, or an empty array with \c errorMessage set.
	*/
	static QByteArray CreateRecoveryDocument(
				const QByteArray& masterKey,
				const QByteArray& passphrase,
				QString& errorMessage,
				int costLog2 = DEFAULT_COST_LOG2);

	/**
		\param keyId	ID of the restored key, already checked against the key.
	*/
	static bool OpenRecoveryDocument(
				const QByteArray& document,
				const QByteArray& passphrase,
				QByteArray& masterKey,
				QByteArray& keyId,
				QString& errorMessage);
};


} // namespace imtcrypt


