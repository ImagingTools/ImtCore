// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CRecoveryCodes.h>


// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

// ImtCore includes
#include <imtcrypt/CTotp.h>


namespace imtcrypt
{


namespace
{


const int s_saltSize = 16;
const int s_hashSize = 32;


QByteArray DeriveKey(const QByteArray& code, const QByteArray& salt)
{
	QByteArray key(s_hashSize, Qt::Uninitialized);
	if (PKCS5_PBKDF2_HMAC(
				code.constData(),
				int(code.size()),
				reinterpret_cast<const unsigned char*>(salt.constData()),
				int(salt.size()),
				CRecoveryCodes::ITERATIONS,
				EVP_sha256(),
				s_hashSize,
				reinterpret_cast<unsigned char*>(key.data())) != 1){
		return QByteArray();
	}

	return key;
}


} // anonymous namespace


QByteArrayList CRecoveryCodes::GenerateCodes(int count)
{
	QByteArrayList retVal;

	for (int index = 0; index < count; ++index){
		// 7 random bytes give 56 bits, of which the first 50 make the 10 characters
		QByteArray randomBytes(7, Qt::Uninitialized);
		if (RAND_bytes(reinterpret_cast<unsigned char*>(randomBytes.data()), int(randomBytes.size())) != 1){
			return QByteArrayList();
		}

		const QByteArray code = CTotp::EncodeBase32(randomBytes).left(CODE_LENGTH);
		retVal.append(code.left(CODE_LENGTH / 2) + '-' + code.mid(CODE_LENGTH / 2));
	}

	return retVal;
}


QByteArray CRecoveryCodes::NormalizeCode(const QByteArray& code)
{
	QByteArray retVal;
	retVal.reserve(code.size());
	for (const char character : code){
		if (character == '-' || character == ' '){
			continue;
		}

		retVal.append((character >= 'a' && character <= 'z') ? char(character - 'a' + 'A') : character);
	}

	return retVal;
}


QByteArray CRecoveryCodes::HashCode(const QByteArray& code)
{
	const QByteArray normalizedCode = NormalizeCode(code);
	if (normalizedCode.size() != CODE_LENGTH){
		return QByteArray();
	}

	QByteArray salt(s_saltSize, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), s_saltSize) != 1){
		return QByteArray();
	}

	const QByteArray key = DeriveKey(normalizedCode, salt);
	if (key.isEmpty()){
		return QByteArray();
	}

	return salt.toHex() + '$' + key.toHex();
}


bool CRecoveryCodes::VerifyCode(const QByteArray& code, const QByteArray& storedHash)
{
	const QByteArray normalizedCode = NormalizeCode(code);
	const int separatorIndex = storedHash.indexOf('$');
	if (normalizedCode.size() != CODE_LENGTH || separatorIndex <= 0){
		return false;
	}

	const QByteArray salt = QByteArray::fromHex(storedHash.left(separatorIndex));
	const QByteArray expectedKey = QByteArray::fromHex(storedHash.mid(separatorIndex + 1));
	if (salt.size() != s_saltSize || expectedKey.size() != s_hashSize){
		return false;
	}

	const QByteArray key = DeriveKey(normalizedCode, salt);

	return key.size() == expectedKey.size() && CRYPTO_memcmp(key.constData(), expectedKey.constData(), size_t(key.size())) == 0;
}


} // namespace imtcrypt


