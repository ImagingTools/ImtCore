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

	/**
		How the master key is protected, for status pages, e.g. "Windows DPAPI".
	*/
	virtual QString GetProtectionName() const = 0;

	/**
		Recovery: the master key itself, for a recovery file. Not supported by wrappers that never hold the key
		(TPM, HSM, Vault); they return false.
	*/
	virtual bool ExportKey(QByteArray& key, QString& errorMessage) const = 0;
	/**
		Recovery: keep a restored master key.
		\return False if a master key exists already or the wrapper does not support it.
	*/
	virtual bool ImportKey(const QByteArray& key, QString& errorMessage) = 0;

	/**
		Rotation, step 1: a new master key that wraps keys but is not used for anything else yet.
		A key service that keeps the old versions of a key (Vault) adds a new version here; its pending key ID is the
		current one, and committing or discarding changes nothing. Wrappers that cannot rotate return false.
	*/
	virtual bool CreatePendingKey(QByteArray& pendingKeyId, QString& errorMessage) = 0;
	/// Rotation, step 2: wrap the data keys again with the pending key
	virtual bool WrapKeyWithPendingKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const = 0;
	/// Rotation, step 3: the pending key replaces the current one where it is kept
	virtual bool CommitPendingKey(QString& errorMessage) = 0;
	virtual void DiscardPendingKey() = 0;
};


} // namespace imtcrypt


