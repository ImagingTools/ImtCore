// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtcrypt/IHashGenerator.h>
#include <imtcrypt/IPasswordHasher.h>


namespace imtauth
{


/**
	Hash of a new password for storage.
	With a password hasher: a salted PBKDF2 hash of the password (the login is not part of it, so a renamed user
	keeps his password). Without one: the hash of the older format, MD5 of login and password.

	\return Empty if no hash could be created; the caller must then refuse the change.
*/
inline QByteArray CreatePasswordHash(
			const imtcrypt::IPasswordHasher* passwordHasherPtr,
			const imtcrypt::IHashGenerator* legacyHashGeneratorPtr,
			const QByteArray& login,
			const QByteArray& password)
{
	if (passwordHasherPtr != nullptr){
		return passwordHasherPtr->HashPassword(password);
	}

	if (legacyHashGeneratorPtr != nullptr){
		return legacyHashGeneratorPtr->GenerateHash(login + password);
	}

	return QByteArray();
}


/**
	Verify a password against the stored hash of a user.
	With a password hasher every format is verified (and the older one is answered with VR_MATCH_NEEDS_REHASH);
	without one only the older format is compared, in constant time.
	A nonempty value that cannot be checked with the given implementations (a salted hash without a password hasher,
	or a hash of the older format without its generator) is answered with VR_UNVERIFIABLE.
*/
inline imtcrypt::IPasswordHasher::VerificationResult VerifyPasswordHash(
			const imtcrypt::IPasswordHasher* passwordHasherPtr,
			const imtcrypt::IHashGenerator* legacyHashGeneratorPtr,
			const QByteArray& login,
			const QByteArray& password,
			const QByteArray& storedHash)
{
	if (passwordHasherPtr != nullptr){
		// Also for an empty value: the hasher spends the work of a verification on every failure
		return passwordHasherPtr->VerifyPassword(login, password, storedHash);
	}

	if (storedHash.isEmpty()){
		return imtcrypt::IPasswordHasher::VR_MISMATCH;
	}

	// Salted hashes are stored in the PHC string format, which starts with '$'; a hex MD5 never does
	if (legacyHashGeneratorPtr == nullptr || storedHash.startsWith('$')){
		return imtcrypt::IPasswordHasher::VR_UNVERIFIABLE;
	}

	const QByteArray legacyHash = legacyHashGeneratorPtr->GenerateHash(login + password);
	if (legacyHash.isEmpty() || legacyHash.size() != storedHash.size()){
		return imtcrypt::IPasswordHasher::VR_MISMATCH;
	}

	// Constant time: the comparison must not tell how many characters match
	unsigned char difference = 0;
	for (int index = 0; index < legacyHash.size(); ++index){
		difference |= static_cast<unsigned char>(legacyHash.at(index) ^ storedHash.at(index));
	}

	return (difference == 0) ? imtcrypt::IPasswordHasher::VR_MATCH : imtcrypt::IPasswordHasher::VR_MISMATCH;
}


/**
	Whether a verification result is a match.
*/
inline bool IsPasswordMatch(imtcrypt::IPasswordHasher::VerificationResult result)
{
	return result == imtcrypt::IPasswordHasher::VR_MATCH || result == imtcrypt::IPasswordHasher::VR_MATCH_NEEDS_REHASH;
}


} // namespace imtauth


