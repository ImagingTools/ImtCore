// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CMasterKeyRecovery.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>

// ImtCore includes
#include <imtcrypt/CAuthenticatedEncryption.h>
#include <imtcrypt/CMasterKeyWrapperComp.h>
#include <imtcrypt/IMasterKeySource.h>


namespace imtcrypt
{


namespace
{


const char s_format[] = "ImtCoreMasterKeyRecovery";
const int s_formatVersion = 1;
const int s_saltSize = 16;
const int s_scryptR = 8;
const int s_scryptP = 1;
const int s_minCostLog2 = 14;
const int s_maxCostLog2 = 20;


void Wipe(QByteArray& data)
{
	if (!data.isEmpty()){
		OPENSSL_cleanse(data.data(), size_t(data.size()));
	}

	data.clear();
}


bool DeriveKey(const QByteArray& passphrase, const QByteArray& salt, int costLog2, QByteArray& key)
{
	const uint64_t n = uint64_t(1) << costLog2;
	// scrypt needs 128 * r * N bytes; OpenSSL refuses more than maxmem
	const uint64_t maxMemory = 128 * uint64_t(s_scryptR) * n * uint64_t(s_scryptP) + 16 * 1024 * 1024;

	key = QByteArray(CAuthenticatedEncryption::KEY_SIZE, Qt::Uninitialized);
	const int result = EVP_PBE_scrypt(
				passphrase.constData(),
				size_t(passphrase.size()),
				reinterpret_cast<const unsigned char*>(salt.constData()),
				size_t(salt.size()),
				n,
				uint64_t(s_scryptR),
				uint64_t(s_scryptP),
				maxMemory,
				reinterpret_cast<unsigned char*>(key.data()),
				size_t(key.size()));
	if (result != 1){
		Wipe(key);

		return false;
	}

	return true;
}


QByteArray GetContext(const QByteArray& keyId)
{
	return QByteArrayLiteral("imtcore-recovery/v1/") + keyId;
}


} // namespace


QByteArray CMasterKeyRecovery::CreateRecoveryDocument(const QByteArray& masterKey, const QByteArray& passphrase, QString& errorMessage, int costLog2)
{
	if (masterKey.size() != IMasterKeySource::KEY_SIZE){
		errorMessage = QStringLiteral("A master key has %1 bytes").arg(int(IMasterKeySource::KEY_SIZE));

		return QByteArray();
	}

	if (QString::fromUtf8(passphrase).size() < MIN_PASSPHRASE_LENGTH){
		errorMessage = QStringLiteral("The passphrase needs at least %1 characters").arg(int(MIN_PASSPHRASE_LENGTH));

		return QByteArray();
	}

	if (costLog2 < s_minCostLog2 || costLog2 > s_maxCostLog2){
		errorMessage = QStringLiteral("The scrypt cost must be 2^%1 to 2^%2").arg(s_minCostLog2).arg(s_maxCostLog2);

		return QByteArray();
	}

	QByteArray salt(s_saltSize, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(salt.data()), s_saltSize) != 1){
		errorMessage = QStringLiteral("No random bytes for the recovery file");

		return QByteArray();
	}

	QByteArray derivedKey;
	if (!DeriveKey(passphrase, salt, costLog2, derivedKey)){
		errorMessage = QStringLiteral("The key of the recovery file cannot be derived");

		return QByteArray();
	}

	const QByteArray keyId = CMasterKeyWrapperComp::CalculateKeyId(masterKey);
	const QByteArray encryptedKey = CAuthenticatedEncryption::Encrypt(derivedKey, masterKey, GetContext(keyId));
	Wipe(derivedKey);
	if (encryptedKey.isEmpty()){
		errorMessage = QStringLiteral("The master key cannot be encrypted");

		return QByteArray();
	}

	QJsonObject kdf;
	kdf.insert(QStringLiteral("name"), QStringLiteral("scrypt"));
	kdf.insert(QStringLiteral("costLog2"), costLog2);
	kdf.insert(QStringLiteral("r"), s_scryptR);
	kdf.insert(QStringLiteral("p"), s_scryptP);
	kdf.insert(QStringLiteral("salt"), QString::fromLatin1(salt.toBase64()));

	QJsonObject root;
	root.insert(QStringLiteral("format"), QLatin1String(s_format));
	root.insert(QStringLiteral("version"), s_formatVersion);
	root.insert(QStringLiteral("keyId"), QString::fromLatin1(keyId));
	root.insert(QStringLiteral("created"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
	root.insert(QStringLiteral("kdf"), kdf);
	root.insert(QStringLiteral("key"), QString::fromLatin1(encryptedKey.toBase64()));

	return QJsonDocument(root).toJson(QJsonDocument::Indented);
}


bool CMasterKeyRecovery::OpenRecoveryDocument(const QByteArray& document, const QByteArray& passphrase, QByteArray& masterKey, QByteArray& keyId, QString& errorMessage)
{
	QJsonParseError parseError;
	const QJsonDocument jsonDocument = QJsonDocument::fromJson(document, &parseError);
	const QJsonObject root = jsonDocument.object();
	if (parseError.error != QJsonParseError::NoError || root.value(QStringLiteral("format")).toString() != QLatin1String(s_format)){
		errorMessage = QStringLiteral("This is no recovery file of a master key");

		return false;
	}

	if (root.value(QStringLiteral("version")).toInt(0) != s_formatVersion){
		errorMessage = QStringLiteral("The recovery file has an unknown version");

		return false;
	}

	const QJsonObject kdf = root.value(QStringLiteral("kdf")).toObject();
	const int costLog2 = kdf.value(QStringLiteral("costLog2")).toInt(0);
	const QByteArray::FromBase64Result salt = QByteArray::fromBase64Encoding(kdf.value(QStringLiteral("salt")).toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
	const QByteArray::FromBase64Result encryptedKey = QByteArray::fromBase64Encoding(root.value(QStringLiteral("key")).toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
	const QByteArray storedKeyId = root.value(QStringLiteral("keyId")).toString().toLatin1();

	// Only the parameters this code writes: a file must not make the import use unlimited memory or a weak setting
	const bool isValid =
				kdf.value(QStringLiteral("name")).toString() == QLatin1String("scrypt") &&
				kdf.value(QStringLiteral("r")).toInt(0) == s_scryptR &&
				kdf.value(QStringLiteral("p")).toInt(0) == s_scryptP &&
				costLog2 >= s_minCostLog2 && costLog2 <= s_maxCostLog2 &&
				salt && salt.decoded.size() == s_saltSize &&
				encryptedKey && !encryptedKey.decoded.isEmpty() &&
				!storedKeyId.isEmpty();
	if (!isValid){
		errorMessage = QStringLiteral("The recovery file is damaged");

		return false;
	}

	QByteArray derivedKey;
	if (!DeriveKey(passphrase, salt.decoded, costLog2, derivedKey)){
		errorMessage = QStringLiteral("The key of the recovery file cannot be derived");

		return false;
	}

	QByteArray key;
	const bool isDecrypted = CAuthenticatedEncryption::Decrypt(derivedKey, encryptedKey.decoded, GetContext(storedKeyId), key);
	Wipe(derivedKey);
	if (!isDecrypted){
		errorMessage = QStringLiteral("Wrong passphrase or damaged recovery file");

		return false;
	}

	if (key.size() != IMasterKeySource::KEY_SIZE || CMasterKeyWrapperComp::CalculateKeyId(key) != storedKeyId){
		Wipe(key);
		errorMessage = QStringLiteral("The recovery file is damaged");

		return false;
	}

	masterKey = key;
	keyId = storedKeyId;
	Wipe(key);

	return true;
}


} // namespace imtcrypt


