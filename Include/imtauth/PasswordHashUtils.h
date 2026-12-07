// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/IUserInfo.h>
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


/**
	Replace every occurrence of a hash in the stored password fields of a user: the current hash and the password
	history. Used after the storage replaced the same hash, so the user in memory does not write the old one back.
*/
inline void ReplacePasswordHashOfUser(IUserInfo& userInfo, const QByteArray& oldHash, const QByteArray& newHash)
{
	if (oldHash.isEmpty() || oldHash == newHash){
		return;
	}

	if (userInfo.GetPasswordHash() == oldHash){
		userInfo.SetPasswordHash(newHash);
	}

	QByteArrayList passwordHistory = userInfo.GetPasswordHistory();
	if (passwordHistory.contains(oldHash)){
		for (QByteArray& passwordHash : passwordHistory){
			if (passwordHash == oldHash){
				passwordHash = newHash;
			}
		}

		userInfo.SetPasswordHistory(passwordHistory);
	}
}


/**
	Work factor of a stored hash, to tell a renewed hash of the same password from the one it replaced:
	0 for a hash of the older format (MD5 of login and password), the iteration count for a PBKDF2 hash,
	-1 for an empty value or a value of another algorithm, which cannot be compared.
*/
inline qint64 GetPasswordHashWorkFactor(const QByteArray& storedHash)
{
	if (storedHash.isEmpty()){
		return -1;
	}

	if (!storedHash.startsWith('$')){
		return 0;
	}

	static const QByteArray s_pbkdf2Prefix = QByteArrayLiteral("$pbkdf2-sha256$i=");
	if (!storedHash.startsWith(s_pbkdf2Prefix)){
		return -1;
	}

	const int end = storedHash.indexOf('$', s_pbkdf2Prefix.size());
	bool isNumber = false;
	const qint64 iterations = storedHash.mid(s_pbkdf2Prefix.size(), end - s_pbkdf2Prefix.size()).toLongLong(&isNumber);

	return (isNumber && iterations > 0) ? iterations : -1;
}


/**
	Keep the stored credential when a user is saved from an older copy that did not change the password.
	An editor works on a copy loaded earlier. Saved without a new password, the copy would write back the credential
	it was loaded with and undo what happened since:
	- a newer password change (the stored change time is later): the stored hash, history and change time are taken;
	- a renewal of the same password at sign-in (same change time, the stored hash is stronger than the copy's, e.g.
	  PBKDF2 instead of MD5): the stored hash and history are taken.
	A copy that set a new password has a later change time, and a copy that renewed the hash itself has the stronger
	hash, so both are kept.

	\return \c true if the copy was changed.
*/
inline bool KeepNewerStoredCredential(IUserInfo& userInfo, const IUserInfo& storedUserInfo)
{
	const QDateTime changedAt = userInfo.GetPasswordChangedAt();
	const QDateTime storedChangedAt = storedUserInfo.GetPasswordChangedAt();

	const bool isStoredChangeNewer = storedChangedAt.isValid() && (!changedAt.isValid() || storedChangedAt > changedAt);
	if (isStoredChangeNewer){
		userInfo.SetPasswordHash(storedUserInfo.GetPasswordHash());
		userInfo.SetPasswordHistory(storedUserInfo.GetPasswordHistory());
		userInfo.SetPasswordChangedAt(storedChangedAt);

		return true;
	}

	if (changedAt != storedChangedAt || userInfo.GetPasswordHash() == storedUserInfo.GetPasswordHash()){
		return false;
	}

	const qint64 workFactor = GetPasswordHashWorkFactor(userInfo.GetPasswordHash());
	const qint64 storedWorkFactor = GetPasswordHashWorkFactor(storedUserInfo.GetPasswordHash());
	if (workFactor < 0 || storedWorkFactor <= workFactor){
		return false;
	}

	userInfo.SetPasswordHash(storedUserInfo.GetPasswordHash());
	userInfo.SetPasswordHistory(storedUserInfo.GetPasswordHistory());

	return true;
}


} // namespace imtauth


