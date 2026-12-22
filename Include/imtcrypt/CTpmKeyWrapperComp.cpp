// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CTpmKeyWrapperComp.h>


// Qt includes
#include <QtCore/QCryptographicHash>

// OpenSSL includes
#include <openssl/crypto.h>

#if defined(Q_OS_WIN)
// Windows includes
#include <windows.h>
#include <ncrypt.h>
#pragma comment(lib, "ncrypt.lib")
#endif


namespace imtcrypt
{


namespace
{


const unsigned char s_formatVersion = 3;
const int s_contextHashSize = 16;


QByteArray GetContextHash(const QByteArray& context)
{
	return QCryptographicHash::hash(QByteArrayLiteral("imtcore-wrap/v1/") + context, QCryptographicHash::Sha256).left(s_contextHashSize);
}


#if defined(Q_OS_WIN)

void Wipe(QByteArray& data)
{
	if (!data.isEmpty()){
		OPENSSL_cleanse(data.data(), size_t(data.size()));
	}

	data.clear();
}


/// Provider and key handles, freed when it goes out of scope
class CTpmKey
{
public:
	CTpmKey(): m_provider(0), m_key(0)
	{
	}

	~CTpmKey()
	{
		if (m_key != 0){
			NCryptFreeObject(m_key);
		}

		if (m_provider != 0){
			NCryptFreeObject(m_provider);
		}
	}

	/// \return ERROR_SUCCESS, NTE_BAD_KEYSET if there is no such key, or another error
	SECURITY_STATUS Open(const QString& keyName, bool isMachineKey)
	{
		SECURITY_STATUS status = NCryptOpenStorageProvider(&m_provider, MS_PLATFORM_CRYPTO_PROVIDER, 0);
		if (status != ERROR_SUCCESS){
			return status;
		}

		return NCryptOpenKey(m_provider, &m_key, reinterpret_cast<LPCWSTR>(keyName.utf16()), 0, isMachineKey ? NCRYPT_MACHINE_KEY_FLAG : 0);
	}

	SECURITY_STATUS Create(const QString& keyName, bool isMachineKey)
	{
		SECURITY_STATUS status = NCryptOpenStorageProvider(&m_provider, MS_PLATFORM_CRYPTO_PROVIDER, 0);
		if (status != ERROR_SUCCESS){
			return status;
		}

		status = NCryptCreatePersistedKey(m_provider, &m_key, BCRYPT_RSA_ALGORITHM, reinterpret_cast<LPCWSTR>(keyName.utf16()), 0, isMachineKey ? NCRYPT_MACHINE_KEY_FLAG : 0);
		if (status != ERROR_SUCCESS){
			return status;
		}

		DWORD keyLength = 2048;
		status = NCryptSetProperty(m_key, NCRYPT_LENGTH_PROPERTY, reinterpret_cast<PBYTE>(&keyLength), sizeof(keyLength), 0);
		if (status != ERROR_SUCCESS){
			return status;
		}

		return NCryptFinalizeKey(m_key, 0);
	}

	NCRYPT_KEY_HANDLE GetKey() const
	{
		return m_key;
	}

private:
	NCRYPT_PROV_HANDLE m_provider;
	NCRYPT_KEY_HANDLE m_key;
};


QString GetStatusText(SECURITY_STATUS status)
{
	return QStringLiteral("0x%1").arg(quint32(status), 8, 16, QLatin1Char('0'));
}

#endif


} // namespace


// reimplemented (IKeyWrapper)

IKeyWrapper::KeyState CTpmKeyWrapperComp::GetKeyState(QString* errorMessagePtr) const
{
#if defined(Q_OS_WIN)
	QMutexLocker locker(&m_mutex);

	CTpmKey tpmKey;
	const SECURITY_STATUS status = tpmKey.Open(*m_keyNameAttrPtr, *m_isMachineKeyAttrPtr);
	if (status == ERROR_SUCCESS){
		return KS_AVAILABLE;
	}

	if (status == NTE_BAD_KEYSET){
		return KS_MISSING;
	}

	if (errorMessagePtr != nullptr){
		*errorMessagePtr = QStringLiteral("The TPM key cannot be opened (%1)").arg(GetStatusText(status));
	}

	return KS_FAILED;
#else
	if (errorMessagePtr != nullptr){
		*errorMessagePtr = QStringLiteral("A TPM key through the Windows Platform Crypto Provider exists on Windows only");
	}

	return KS_FAILED;
#endif
}


bool CTpmKeyWrapperComp::CreateKey(QString& errorMessage)
{
#if defined(Q_OS_WIN)
	QMutexLocker locker(&m_mutex);

	{
		CTpmKey existing;
		const SECURITY_STATUS status = existing.Open(*m_keyNameAttrPtr, *m_isMachineKeyAttrPtr);
		if (status != NTE_BAD_KEYSET){
			errorMessage = status == ERROR_SUCCESS ?
						QStringLiteral("The TPM holds the key already") :
						QStringLiteral("The TPM key cannot be opened (%1)").arg(GetStatusText(status));

			return false;
		}
	}

	CTpmKey tpmKey;
	const SECURITY_STATUS status = tpmKey.Create(*m_keyNameAttrPtr, *m_isMachineKeyAttrPtr);
	if (status != ERROR_SUCCESS){
		errorMessage = QStringLiteral("The TPM cannot create the key (%1)").arg(GetStatusText(status));

		return false;
	}

	locker.unlock();
	SendInfoMessage(0, QStringLiteral("A new master key was created in the TPM"), "CTpmKeyWrapperComp");

	return true;
#else
	errorMessage = QStringLiteral("A TPM key through the Windows Platform Crypto Provider exists on Windows only");

	return false;
#endif
}


QByteArray CTpmKeyWrapperComp::GetKeyId() const
{
#if defined(Q_OS_WIN)
	QMutexLocker locker(&m_mutex);

	CTpmKey tpmKey;
	if (tpmKey.Open(*m_keyNameAttrPtr, *m_isMachineKeyAttrPtr) != ERROR_SUCCESS){
		return QByteArray();
	}

	DWORD size = 0;
	if (NCryptExportKey(tpmKey.GetKey(), 0, BCRYPT_RSAPUBLIC_BLOB, nullptr, nullptr, 0, &size, 0) != ERROR_SUCCESS || size == 0){
		return QByteArray();
	}

	QByteArray publicKey(int(size), '\0');
	if (NCryptExportKey(tpmKey.GetKey(), 0, BCRYPT_RSAPUBLIC_BLOB, nullptr, reinterpret_cast<PBYTE>(publicKey.data()), size, &size, 0) != ERROR_SUCCESS){
		return QByteArray();
	}

	publicKey.resize(int(size));

	return QCryptographicHash::hash(QByteArrayLiteral("tpm/") + publicKey, QCryptographicHash::Sha256).left(8).toHex();
#else
	return QByteArray();
#endif
}


bool CTpmKeyWrapperComp::WrapKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const
{
#if defined(Q_OS_WIN)
	QMutexLocker locker(&m_mutex);

	CTpmKey tpmKey;
	if (tpmKey.Open(*m_keyNameAttrPtr, *m_isMachineKeyAttrPtr) != ERROR_SUCCESS){
		return false;
	}

	QByteArray input = CreateBoundKey(key, context);
	BCRYPT_OAEP_PADDING_INFO padding = {BCRYPT_SHA256_ALGORITHM, nullptr, 0};
	DWORD size = 0;
	SECURITY_STATUS status = NCryptEncrypt(tpmKey.GetKey(), reinterpret_cast<PBYTE>(input.data()), DWORD(input.size()), &padding, nullptr, 0, &size, NCRYPT_PAD_OAEP_FLAG);
	if (status != ERROR_SUCCESS || size == 0){
		Wipe(input);

		return false;
	}

	QByteArray output(int(size), '\0');
	status = NCryptEncrypt(tpmKey.GetKey(), reinterpret_cast<PBYTE>(input.data()), DWORD(input.size()), &padding, reinterpret_cast<PBYTE>(output.data()), size, &size, NCRYPT_PAD_OAEP_FLAG);
	Wipe(input);
	if (status != ERROR_SUCCESS){
		return false;
	}

	output.resize(int(size));
	wrappedKey = QByteArray(1, char(s_formatVersion)) + output;

	return true;
#else
	Q_UNUSED(key);
	Q_UNUSED(context);
	Q_UNUSED(wrappedKey);

	return false;
#endif
}


bool CTpmKeyWrapperComp::UnwrapKey(const QByteArray& wrappedKey, const QByteArray& context, QByteArray& key) const
{
#if defined(Q_OS_WIN)
	if (wrappedKey.size() < 2 || quint8(wrappedKey.at(0)) != s_formatVersion){
		return false;
	}

	QMutexLocker locker(&m_mutex);

	CTpmKey tpmKey;
	if (tpmKey.Open(*m_keyNameAttrPtr, *m_isMachineKeyAttrPtr) != ERROR_SUCCESS){
		return false;
	}

	QByteArray input = wrappedKey.mid(1);
	BCRYPT_OAEP_PADDING_INFO padding = {BCRYPT_SHA256_ALGORITHM, nullptr, 0};
	QByteArray output(input.size(), '\0');
	DWORD size = 0;
	const SECURITY_STATUS status = NCryptDecrypt(tpmKey.GetKey(), reinterpret_cast<PBYTE>(input.data()), DWORD(input.size()), &padding, reinterpret_cast<PBYTE>(output.data()), DWORD(output.size()), &size, NCRYPT_PAD_OAEP_FLAG);
	if (status != ERROR_SUCCESS){
		Wipe(output);

		return false;
	}

	output.resize(int(size));
	const bool isOpened = OpenBoundKey(output, context, key);
	Wipe(output);

	return isOpened;
#else
	Q_UNUSED(wrappedKey);
	Q_UNUSED(context);
	Q_UNUSED(key);

	return false;
#endif
}


QString CTpmKeyWrapperComp::GetProtectionName() const
{
	return QStringLiteral("TPM (Windows Platform Crypto Provider)");
}


bool CTpmKeyWrapperComp::ExportKey(QByteArray& /*key*/, QString& errorMessage) const
{
	errorMessage = QStringLiteral("A TPM key never leaves the TPM");

	return false;
}


bool CTpmKeyWrapperComp::ImportKey(const QByteArray& /*key*/, QString& errorMessage)
{
	errorMessage = QStringLiteral("A key is not imported into the TPM");

	return false;
}


bool CTpmKeyWrapperComp::CreatePendingKey(QByteArray& /*pendingKeyId*/, QString& errorMessage)
{
	errorMessage = QStringLiteral("The TPM key wrapper does not rotate its key");

	return false;
}


bool CTpmKeyWrapperComp::WrapKeyWithPendingKey(const QByteArray& /*key*/, const QByteArray& /*context*/, QByteArray& /*wrappedKey*/) const
{
	return false;
}


bool CTpmKeyWrapperComp::CommitPendingKey(QString& errorMessage)
{
	errorMessage = QStringLiteral("The TPM key wrapper does not rotate its key");

	return false;
}


void CTpmKeyWrapperComp::DiscardPendingKey()
{
}


// public static methods

QByteArray CTpmKeyWrapperComp::CreateBoundKey(const QByteArray& key, const QByteArray& context)
{
	return GetContextHash(context) + key;
}


bool CTpmKeyWrapperComp::OpenBoundKey(const QByteArray& boundKey, const QByteArray& context, QByteArray& key)
{
	const QByteArray expected = GetContextHash(context);
	if (boundKey.size() <= s_contextHashSize || CRYPTO_memcmp(boundKey.constData(), expected.constData(), size_t(s_contextHashSize)) != 0){
		return false;
	}

	key = boundKey.mid(s_contextHashSize);

	return true;
}


} // namespace imtcrypt


