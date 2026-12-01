// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CPasswordHasher.h>


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QThread>

// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>


namespace imtcrypt
{


namespace
{


const QByteArray s_prefix = QByteArrayLiteral("$pbkdf2-sha256$");


QByteArray EncodeBase64(const QByteArray& data)
{
	return data.toBase64(QByteArray::Base64Encoding | QByteArray::OmitTrailingEquals);
}


bool DecodeBase64(const QByteArray& text, QByteArray& data)
{
	const QByteArray::FromBase64Result result = QByteArray::fromBase64Encoding(text, QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
	if (!result){
		return false;
	}

	data = result.decoded;

	return true;
}


bool AreEqual(const QByteArray& first, const QByteArray& second)
{
	return !first.isEmpty() && first.size() == second.size() && CRYPTO_memcmp(first.constData(), second.constData(), size_t(first.size())) == 0;
}


} // anonymous namespace


// public methods

CPasswordHasher::CPasswordHasher()
	:m_iterations(DEFAULT_ITERATIONS),
	m_legacyHashGeneratorPtr(nullptr),
	m_maxParallelDerivations(0)
{
	SetMaxParallelDerivations(0);
}


void CPasswordHasher::SetIterations(int iterations)
{
	m_iterations = qBound(int(MIN_ITERATIONS), iterations, int(MAX_ITERATIONS));
}


int CPasswordHasher::GetIterations() const
{
	return m_iterations;
}


void CPasswordHasher::SetLegacyHashGenerator(const IHashGenerator* generatorPtr)
{
	m_legacyHashGeneratorPtr = generatorPtr;
}


void CPasswordHasher::SetMaxParallelDerivations(int count)
{
	if (count <= 0){
		count = qMax(1, QThread::idealThreadCount() / 2);
	}

	if (count > m_maxParallelDerivations){
		m_derivationSemaphore.release(count - m_maxParallelDerivations);
	}
	else if (count < m_maxParallelDerivations){
		m_derivationSemaphore.acquire(m_maxParallelDerivations - count);
	}

	m_maxParallelDerivations = count;
}


int CPasswordHasher::GetMaxParallelDerivations() const
{
	return m_maxParallelDerivations;
}


// reimplemented (IPasswordHasher)

QByteArray CPasswordHasher::HashPassword(const QByteArray& password) const
{
	if (password.size() > MAX_PASSWORD_SIZE){
		return QByteArray();
	}

	QByteArray salt(SALT_SIZE, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), SALT_SIZE) != 1){
		return QByteArray();
	}

	const QByteArray key = DeriveKeyLimited(password, salt, m_iterations);
	if (key.isEmpty()){
		return QByteArray();
	}

	return s_prefix + "i=" + QByteArray::number(m_iterations) + '$' + EncodeBase64(salt) + '$' + EncodeBase64(key);
}


IPasswordHasher::VerificationResult CPasswordHasher::VerifyPassword(const QByteArray& login, const QByteArray& password, const QByteArray& storedHash) const
{
	if (password.size() > MAX_PASSWORD_SIZE){
		return VR_MISMATCH;
	}

	if (storedHash.isEmpty()){
		return FailAfterWork(password, VR_MISMATCH);
	}

	if (!IsHashOfThisFormat(storedHash)){
		// The older format: hex MD5 of login and password, without salt. A value in the PHC string format of another
		// algorithm starts with '$', which a hex MD5 never does.
		if (m_legacyHashGeneratorPtr == nullptr || storedHash.startsWith('$')){
			return FailAfterWork(password, VR_UNVERIFIABLE);
		}

		const QByteArray legacyHash = m_legacyHashGeneratorPtr->GenerateHash(login + password);
		if (!AreEqual(legacyHash, storedHash)){
			return FailAfterWork(password, VR_MISMATCH);
		}

		return VR_MATCH_NEEDS_REHASH;
	}

	// $pbkdf2-sha256$i=<n>$<salt>$<hash>
	const QByteArrayList parts = storedHash.mid(s_prefix.size()).split('$');
	if (parts.size() != 3 || !parts[0].startsWith("i=")){
		return FailAfterWork(password, VR_MISMATCH);
	}

	bool isNumber = false;
	const int iterations = parts[0].mid(2).toInt(&isNumber);
	if (!isNumber || iterations < 1000 || iterations > MAX_ITERATIONS){
		return FailAfterWork(password, VR_MISMATCH);
	}

	QByteArray salt;
	QByteArray expectedKey;
	if (!DecodeBase64(parts[1], salt) || !DecodeBase64(parts[2], expectedKey) || salt.size() < 8 || expectedKey.size() != HASH_SIZE){
		return FailAfterWork(password, VR_MISMATCH);
	}

	if (!AreEqual(DeriveKeyLimited(password, salt, iterations), expectedKey)){
		// A weaker stored hash is padded up to the configured work, so a failure takes as long as for an unknown login
		if (iterations < m_iterations){
			DeriveKeyLimited(password, QByteArray(SALT_SIZE, '\0'), m_iterations - iterations);
		}

		return VR_MISMATCH;
	}

	return (iterations < m_iterations || salt.size() != SALT_SIZE) ? VR_MATCH_NEEDS_REHASH : VR_MATCH;
}


bool CPasswordHasher::IsHashOfThisFormat(const QByteArray& storedHash)
{
	return storedHash.startsWith(s_prefix);
}


QByteArray CPasswordHasher::DeriveKey(const QByteArray& password, const QByteArray& salt, int iterations)
{
	QByteArray key(HASH_SIZE, Qt::Uninitialized);
	if (PKCS5_PBKDF2_HMAC(
				password.constData(),
				int(password.size()),
				reinterpret_cast<const unsigned char*>(salt.constData()),
				int(salt.size()),
				iterations,
				EVP_sha256(),
				HASH_SIZE,
				reinterpret_cast<unsigned char*>(key.data())) != 1){
		return QByteArray();
	}

	return key;
}


// private methods

IPasswordHasher::VerificationResult CPasswordHasher::FailAfterWork(const QByteArray& password, VerificationResult result) const
{
	// The work of a verification of a current hash, so a failure takes the same time for every kind of stored value
	DeriveKeyLimited(password, QByteArray(SALT_SIZE, '\0'), m_iterations);

	return result;
}


QByteArray CPasswordHasher::DeriveKeyLimited(const QByteArray& password, const QByteArray& salt, int iterations) const
{
	m_derivationSemaphore.acquire();
	const QByteArray key = DeriveKey(password, salt, iterations);
	m_derivationSemaphore.release();

	return key;
}


} // namespace imtcrypt


