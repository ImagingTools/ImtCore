// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtcrypt
{


/**
	Hashing of passwords for storage: a slow key derivation with a random salt per password.
	The stored value names its algorithm and parameters, so a verification works for older parameters and
	tells when the hash should be renewed. Passwords are never logged.

	\ingroup Cryptography
*/
class IPasswordHasher: virtual public istd::IPolymorphic
{
public:
	enum VerificationResult
	{
		/// The password does not match, or the stored value is unknown or damaged
		VR_MISMATCH,
		/// The password matches
		VR_MATCH,
		/// The password matches a hash of an older algorithm or with weaker parameters: store a new hash
		VR_MATCH_NEEDS_REHASH,
		/// The stored value cannot be checked here: its format is not supported, or the generator it needs is not set
		VR_UNVERIFIABLE
	};

	/**
		Hash a password for storage.
		\return The value to store, or an empty value if no random salt could be created.
	*/
	virtual QByteArray HashPassword(const QByteArray& password) const = 0;

	/**
		Verify a password against a stored value, in constant time for values of the same kind.
		A failed verification costs the work of a verification of a current hash whatever the stored value is
		(empty, damaged or of the older format), so the answer time does not tell the stored format or whether
		there is a stored value at all.
		\param login	Login of the user: only the hashes of the older format (MD5 of login and password) include it.
	*/
	virtual VerificationResult VerifyPassword(const QByteArray& login, const QByteArray& password, const QByteArray& storedHash) const = 0;
};


} // namespace imtcrypt


