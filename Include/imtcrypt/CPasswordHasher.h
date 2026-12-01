// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QSemaphore>

// ImtCore includes
#include <imtcrypt/IHashGenerator.h>
#include <imtcrypt/IPasswordHasher.h>


namespace imtcrypt
{


/**
	Password hashing with PBKDF2-HMAC-SHA256 (OpenSSL), a random 16-byte salt per password and, by default,
	600 000 iterations (OWASP 2023). The stored value has the PHC string format:

		$pbkdf2-sha256$i=<iterations>$<salt>$<hash>

	with salt and hash in standard Base64 without padding.

	Values of the older format (hex MD5 of login and password, without salt) are verified with the legacy
	hash generator when one is set, and answered with VR_MATCH_NEEDS_REHASH, so the caller stores a new hash
	at the next successful sign-in; without the generator they are answered with VR_UNVERIFIABLE.
	Values with fewer iterations than configured are answered with VR_MATCH_NEEDS_REHASH too.
	A failed verification of an empty, damaged or older-format value costs one derivation with the configured
	iterations, as a failed verification of a current hash does.

	At most the set number of derivations run at the same time; further callers wait. Sign-in attempts, which every
	client can send, therefore take at most these cores and leave the others to the rest of the server.

	\ingroup Cryptography
*/
class CPasswordHasher: virtual public IPasswordHasher
{
public:
	enum
	{
		DEFAULT_ITERATIONS = 600000,
		MIN_ITERATIONS = 100000,
		/// Highest accepted in a stored value: a damaged value must not stall the server
		MAX_ITERATIONS = 10000000,
		SALT_SIZE = 16,
		HASH_SIZE = 32,
		/// Longer passwords are refused: hashing them is a cost without a gain
		MAX_PASSWORD_SIZE = 4096
	};

	CPasswordHasher();

	void SetIterations(int iterations);
	int GetIterations() const;

	/**
		Generator of the hashes of the older format, used only to verify them. Without it they never match.
	*/
	void SetLegacyHashGenerator(const IHashGenerator* generatorPtr);

	/**
		Highest number of key derivations running at the same time. 0 or less: half of the cores, at least one.
		Set it before the hasher is used.
	*/
	void SetMaxParallelDerivations(int count);
	int GetMaxParallelDerivations() const;

	// reimplemented (IPasswordHasher)
	virtual QByteArray HashPassword(const QByteArray& password) const override;
	virtual VerificationResult VerifyPassword(const QByteArray& login, const QByteArray& password, const QByteArray& storedHash) const override;

	/**
		Whether a stored value has the format of this hasher.
	*/
	static bool IsHashOfThisFormat(const QByteArray& storedHash);

	static QByteArray DeriveKey(const QByteArray& password, const QByteArray& salt, int iterations);

private:
	/**
		Spend the work of a verification of a current hash and return the given failure.
	*/
	VerificationResult FailAfterWork(const QByteArray& password, VerificationResult result) const;

	/**
		DeriveKey within the limit of parallel derivations.
	*/
	QByteArray DeriveKeyLimited(const QByteArray& password, const QByteArray& salt, int iterations) const;

	int m_iterations;
	const IHashGenerator* m_legacyHashGeneratorPtr;
	int m_maxParallelDerivations;
	mutable QSemaphore m_derivationSemaphore;
};


} // namespace imtcrypt


