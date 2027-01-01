// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CAesGcmSecretProtectorComp.h>


// Qt includes
#include <QtCore/QDebug>

// STL includes
#include <memory>

// OpenSSL includes
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/crypto.h>

// ImtCore includes
#include <imtcrypt/CAuthenticatedEncryption.h>


namespace imtcrypt
{


namespace
{


const char s_formatVersion = 1;
const int s_keySize = 32;
const int s_nonceSize = 12;
const int s_tagSize = 16;


struct CipherContextDeleter
{
	void operator()(EVP_CIPHER_CTX* contextPtr) const
	{
		EVP_CIPHER_CTX_free(contextPtr);
	}
};


typedef std::unique_ptr<EVP_CIPHER_CTX, CipherContextDeleter> CipherContextPtr;


} // namespace


// public methods

// reimplemented (ISecretProtector)

bool CAesGcmSecretProtectorComp::Protect(const QByteArray& secret, QByteArray& protectedSecret) const
{
	protectedSecret.clear();

	const QByteArray key = GetKey(true);
	if (key.size() != s_keySize){
		return false;
	}

	QByteArray nonce(s_nonceSize, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(nonce.data()), s_nonceSize) != 1){
		return false;
	}

	CipherContextPtr contextPtr(EVP_CIPHER_CTX_new());
	if (!contextPtr){
		return false;
	}

	if (EVP_EncryptInit_ex(contextPtr.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
				|| EVP_CIPHER_CTX_ctrl(contextPtr.get(), EVP_CTRL_GCM_SET_IVLEN, s_nonceSize, nullptr) != 1
				|| EVP_EncryptInit_ex(
							contextPtr.get(),
							nullptr,
							nullptr,
							reinterpret_cast<const unsigned char*>(key.constData()),
							reinterpret_cast<const unsigned char*>(nonce.constData())) != 1){
		return false;
	}

	QByteArray cipherText(secret.size(), Qt::Uninitialized);
	int length = 0;
	if (!secret.isEmpty()
				&& EVP_EncryptUpdate(
							contextPtr.get(),
							reinterpret_cast<unsigned char*>(cipherText.data()),
							&length,
							reinterpret_cast<const unsigned char*>(secret.constData()),
							secret.size()) != 1){
		return false;
	}

	int finalLength = 0;
	if (EVP_EncryptFinal_ex(contextPtr.get(), reinterpret_cast<unsigned char*>(cipherText.data()) + length, &finalLength) != 1){
		return false;
	}
	cipherText.resize(length + finalLength);

	QByteArray tag(s_tagSize, Qt::Uninitialized);
	if (EVP_CIPHER_CTX_ctrl(contextPtr.get(), EVP_CTRL_GCM_GET_TAG, s_tagSize, tag.data()) != 1){
		return false;
	}

	protectedSecret.reserve(1 + s_nonceSize + cipherText.size() + s_tagSize);
	protectedSecret.append(s_formatVersion);
	protectedSecret.append(nonce);
	protectedSecret.append(cipherText);
	protectedSecret.append(tag);

	return true;
}


bool CAesGcmSecretProtectorComp::Unprotect(const QByteArray& protectedSecret, QByteArray& secret) const
{
	secret.clear();

	const QByteArray key = GetKey(false);
	if (key.size() != s_keySize){
		return false;
	}

	if (protectedSecret.size() < 1 + s_nonceSize + s_tagSize || protectedSecret.at(0) != s_formatVersion){
		return false;
	}

	const QByteArray nonce = protectedSecret.mid(1, s_nonceSize);
	const QByteArray cipherText = protectedSecret.mid(1 + s_nonceSize, protectedSecret.size() - 1 - s_nonceSize - s_tagSize);
	QByteArray tag = protectedSecret.right(s_tagSize);

	CipherContextPtr contextPtr(EVP_CIPHER_CTX_new());
	if (!contextPtr){
		return false;
	}

	if (EVP_DecryptInit_ex(contextPtr.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
				|| EVP_CIPHER_CTX_ctrl(contextPtr.get(), EVP_CTRL_GCM_SET_IVLEN, s_nonceSize, nullptr) != 1
				|| EVP_DecryptInit_ex(
							contextPtr.get(),
							nullptr,
							nullptr,
							reinterpret_cast<const unsigned char*>(key.constData()),
							reinterpret_cast<const unsigned char*>(nonce.constData())) != 1){
		return false;
	}

	QByteArray plainText(cipherText.size(), Qt::Uninitialized);
	int length = 0;
	if (!cipherText.isEmpty()
				&& EVP_DecryptUpdate(
							contextPtr.get(),
							reinterpret_cast<unsigned char*>(plainText.data()),
							&length,
							reinterpret_cast<const unsigned char*>(cipherText.constData()),
							cipherText.size()) != 1){
		return false;
	}

	if (EVP_CIPHER_CTX_ctrl(contextPtr.get(), EVP_CTRL_GCM_SET_TAG, s_tagSize, tag.data()) != 1){
		return false;
	}

	int finalLength = 0;
	if (EVP_DecryptFinal_ex(contextPtr.get(), reinterpret_cast<unsigned char*>(plainText.data()) + length, &finalLength) != 1){
		OPENSSL_cleanse(plainText.data(), size_t(plainText.size()));

		return false;
	}

	plainText.resize(length + finalLength);
	secret = plainText;

	return true;
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CAesGcmSecretProtectorComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	const QByteArray environmentVariable = m_keyEnvironmentVariableAttrPtr.IsValid() ? *m_keyEnvironmentVariableAttrPtr : QByteArray();

	QByteArray encodedKey = m_keyAttrPtr.IsValid() ? *m_keyAttrPtr : QByteArray();
	if (encodedKey.trimmed().isEmpty() && !environmentVariable.isEmpty()){
		encodedKey = qgetenv(environmentVariable.constData());
	}

	// A configured but damaged key is an error and is not replaced by the one of the store
	m_isKeyConfigured = !encodedKey.trimmed().isEmpty();
	if (!m_isKeyConfigured && m_secretStoreCompPtr.IsValid()){
		return;
	}

	m_key = QByteArray::fromBase64(encodedKey.trimmed());
	if (m_key.size() != s_keySize){
		m_key.clear();

		qCritical() << "Secret protection key is missing or invalid; set the Key attribute or"
					<< environmentVariable << "to a Base64-encoded 32-byte value, or connect a secret store";
	}
}


// private methods

QByteArray CAesGcmSecretProtectorComp::GetKey(bool isCreationAllowed) const
{
	QMutexLocker locker(&m_keyMutex);

	if (!m_key.isEmpty() || m_isKeyConfigured || !m_secretStoreCompPtr.IsValid()){
		return m_key;
	}

	const QByteArray keyName = *m_storedKeyNameAttrPtr;
	QByteArray storedKey;
	ISecretStore::ReadResult readResult = m_secretStoreCompPtr->GetSecret(keyName, storedKey);
	if (readResult == ISecretStore::RR_NOT_FOUND && isCreationAllowed){
		// Added only if no other server made one meanwhile; the key of the store is read back in any case
		const QByteArray newKey = CAuthenticatedEncryption::GenerateKey();
		if (!newKey.isEmpty()){
			m_secretStoreCompPtr->AddSecret(keyName, newKey.toBase64());
			readResult = m_secretStoreCompPtr->GetSecret(keyName, storedKey);
		}
	}

	if (readResult == ISecretStore::RR_FOUND){
		const QByteArray key = QByteArray::fromBase64(storedKey);
		if (key.size() == s_keySize){
			m_key = key;
		}
	}

	if (m_key.isEmpty() && (isCreationAllowed || readResult != ISecretStore::RR_NOT_FOUND)){
		qCritical() << "Secret protection key" << keyName << "cannot be read from the secret store";
	}

	return m_key;
}


} // namespace imtcrypt


