// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CAuthenticatedEncryption.h>


// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>


namespace imtcrypt
{


namespace
{


const char s_formatVersion = 1;


struct CipherContext
{
	CipherContext()
		:contextPtr(EVP_CIPHER_CTX_new())
	{
	}

	~CipherContext()
	{
		EVP_CIPHER_CTX_free(contextPtr);
	}

	EVP_CIPHER_CTX* contextPtr;
};


} // anonymous namespace


QByteArray CAuthenticatedEncryption::GenerateKey()
{
	QByteArray key(KEY_SIZE, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(key.data()), KEY_SIZE) != 1){
		OPENSSL_cleanse(key.data(), size_t(key.size()));

		return QByteArray();
	}

	return key;
}


QByteArray CAuthenticatedEncryption::Encrypt(const QByteArray& key, const QByteArray& plainText, const QByteArray& associatedData)
{
	if (key.size() != KEY_SIZE){
		return QByteArray();
	}

	QByteArray nonce(NONCE_SIZE, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(nonce.data()), NONCE_SIZE) != 1){
		return QByteArray();
	}

	CipherContext context;
	if (context.contextPtr == nullptr){
		return QByteArray();
	}

	const unsigned char* keyPtr = reinterpret_cast<const unsigned char*>(key.constData());
	const unsigned char* noncePtr = reinterpret_cast<const unsigned char*>(nonce.constData());
	if (EVP_EncryptInit_ex(context.contextPtr, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
				|| EVP_CIPHER_CTX_ctrl(context.contextPtr, EVP_CTRL_GCM_SET_IVLEN, NONCE_SIZE, nullptr) != 1
				|| EVP_EncryptInit_ex(context.contextPtr, nullptr, nullptr, keyPtr, noncePtr) != 1){
		return QByteArray();
	}

	int length = 0;
	if (!associatedData.isEmpty()
				&& EVP_EncryptUpdate(context.contextPtr, nullptr, &length, reinterpret_cast<const unsigned char*>(associatedData.constData()), int(associatedData.size())) != 1){
		return QByteArray();
	}

	QByteArray cipherText(plainText.size() + 16, Qt::Uninitialized);
	int cipherLength = 0;
	if (!plainText.isEmpty()){
		if (EVP_EncryptUpdate(
					context.contextPtr,
					reinterpret_cast<unsigned char*>(cipherText.data()),
					&length,
					reinterpret_cast<const unsigned char*>(plainText.constData()),
					int(plainText.size())) != 1){
			return QByteArray();
		}

		cipherLength = length;
	}

	if (EVP_EncryptFinal_ex(context.contextPtr, reinterpret_cast<unsigned char*>(cipherText.data()) + cipherLength, &length) != 1){
		return QByteArray();
	}

	cipherLength += length;
	cipherText.truncate(cipherLength);

	QByteArray tag(TAG_SIZE, Qt::Uninitialized);
	if (EVP_CIPHER_CTX_ctrl(context.contextPtr, EVP_CTRL_GCM_GET_TAG, TAG_SIZE, tag.data()) != 1){
		return QByteArray();
	}

	return QByteArray(1, s_formatVersion) + nonce + cipherText + tag;
}


bool CAuthenticatedEncryption::Decrypt(const QByteArray& key, const QByteArray& encrypted, const QByteArray& associatedData, QByteArray& plainText)
{
	plainText.clear();

	if (key.size() != KEY_SIZE || encrypted.size() < 1 + NONCE_SIZE + TAG_SIZE || encrypted.at(0) != s_formatVersion){
		return false;
	}

	const QByteArray nonce = encrypted.mid(1, NONCE_SIZE);
	const QByteArray cipherText = encrypted.mid(1 + NONCE_SIZE, encrypted.size() - 1 - NONCE_SIZE - TAG_SIZE);
	QByteArray tag = encrypted.right(TAG_SIZE);

	CipherContext context;
	if (context.contextPtr == nullptr){
		return false;
	}

	const unsigned char* keyPtr = reinterpret_cast<const unsigned char*>(key.constData());
	const unsigned char* noncePtr = reinterpret_cast<const unsigned char*>(nonce.constData());
	if (EVP_DecryptInit_ex(context.contextPtr, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
				|| EVP_CIPHER_CTX_ctrl(context.contextPtr, EVP_CTRL_GCM_SET_IVLEN, NONCE_SIZE, nullptr) != 1
				|| EVP_DecryptInit_ex(context.contextPtr, nullptr, nullptr, keyPtr, noncePtr) != 1){
		return false;
	}

	int length = 0;
	if (!associatedData.isEmpty()
				&& EVP_DecryptUpdate(context.contextPtr, nullptr, &length, reinterpret_cast<const unsigned char*>(associatedData.constData()), int(associatedData.size())) != 1){
		return false;
	}

	QByteArray result(cipherText.size() + 16, Qt::Uninitialized);
	int resultLength = 0;
	if (!cipherText.isEmpty()){
		if (EVP_DecryptUpdate(
					context.contextPtr,
					reinterpret_cast<unsigned char*>(result.data()),
					&length,
					reinterpret_cast<const unsigned char*>(cipherText.constData()),
					int(cipherText.size())) != 1){
			return false;
		}

		resultLength = length;
	}

	if (EVP_CIPHER_CTX_ctrl(context.contextPtr, EVP_CTRL_GCM_SET_TAG, TAG_SIZE, tag.data()) != 1){
		return false;
	}

	// Fails if the value, the tag or the associated data was changed
	if (EVP_DecryptFinal_ex(context.contextPtr, reinterpret_cast<unsigned char*>(result.data()) + resultLength, &length) != 1){
		OPENSSL_cleanse(result.data(), size_t(result.size()));
		return false;
	}

	resultLength += length;
	result.truncate(resultLength);
	plainText = result;

	return true;
}


} // namespace imtcrypt


