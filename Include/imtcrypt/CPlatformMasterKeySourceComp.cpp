// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CPlatformMasterKeySourceComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QSaveFile>

// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/rand.h>

#if defined(Q_OS_WIN)
// Windows includes
#include <windows.h>
#include <dpapi.h>
#pragma comment(lib, "crypt32.lib")
#elif defined(Q_OS_DARWIN)
// Apple includes
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif


namespace imtcrypt
{


namespace
{


void Wipe(QByteArray& data)
{
	if (!data.isEmpty()){
		OPENSSL_cleanse(data.data(), size_t(data.size()));
	}

	data.clear();
}


bool CreateRandomKey(QByteArray& key, QString& errorMessage)
{
	key = QByteArray(IMasterKeySource::KEY_SIZE, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(key.data()), IMasterKeySource::KEY_SIZE) != 1){
		Wipe(key);
		errorMessage = QStringLiteral("No random bytes for a new master key");

		return false;
	}

	return true;
}


#if defined(Q_OS_WIN)

// Binds the protected key to its purpose: another DPAPI blob of the same account does not pass as the key
const char s_dpapiEntropy[] = "ImtCore master key v1";


bool ProtectWithDpapi(const QByteArray& data, bool isMachineScope, QByteArray& protectedData)
{
	DATA_BLOB input;
	input.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(data.constData()));
	input.cbData = DWORD(data.size());
	DATA_BLOB entropy;
	entropy.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(s_dpapiEntropy));
	entropy.cbData = DWORD(sizeof(s_dpapiEntropy) - 1);
	DATA_BLOB output = {};
	const DWORD flags = CRYPTPROTECT_UI_FORBIDDEN | (isMachineScope ? CRYPTPROTECT_LOCAL_MACHINE : 0);
	if (!CryptProtectData(&input, L"ImtCore master key", &entropy, nullptr, nullptr, flags, &output)){
		return false;
	}

	protectedData = QByteArray(reinterpret_cast<const char*>(output.pbData), int(output.cbData));
	LocalFree(output.pbData);

	return true;
}


bool UnprotectWithDpapi(const QByteArray& protectedData, QByteArray& data)
{
	DATA_BLOB input;
	input.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(protectedData.constData()));
	input.cbData = DWORD(protectedData.size());
	DATA_BLOB entropy;
	entropy.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(s_dpapiEntropy));
	entropy.cbData = DWORD(sizeof(s_dpapiEntropy) - 1);
	DATA_BLOB output = {};
	if (!CryptUnprotectData(&input, nullptr, &entropy, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output)){
		return false;
	}

	data = QByteArray(reinterpret_cast<const char*>(output.pbData), int(output.cbData));
	SecureZeroMemory(output.pbData, output.cbData);
	LocalFree(output.pbData);

	return true;
}

#elif defined(Q_OS_DARWIN)

QString GetKeychainErrorText(OSStatus status)
{
	QString retVal = QStringLiteral("error %1").arg(int(status));
	CFStringRef messageRef = SecCopyErrorMessageString(status, nullptr);
	if (messageRef != nullptr){
		retVal = QString::fromCFString(messageRef) + QStringLiteral(" (%1)").arg(int(status));
		CFRelease(messageRef);
	}

	return retVal;
}


CFMutableDictionaryRef CreateKeychainQuery(const QString& service, const QString& account)
{
	CFMutableDictionaryRef queryRef = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	if (queryRef == nullptr){
		return nullptr;
	}

	CFStringRef serviceRef = service.toCFString();
	CFStringRef accountRef = account.toCFString();
	CFDictionarySetValue(queryRef, kSecClass, kSecClassGenericPassword);
	CFDictionarySetValue(queryRef, kSecAttrService, serviceRef);
	CFDictionarySetValue(queryRef, kSecAttrAccount, accountRef);
	CFRelease(serviceRef);
	CFRelease(accountRef);

	return queryRef;
}


IMasterKeySource::KeyState LoadFromKeychain(const QString& service, const QString& account, QByteArray& key, QString& errorMessage)
{
	CFMutableDictionaryRef queryRef = CreateKeychainQuery(service, account);
	if (queryRef == nullptr){
		errorMessage = QStringLiteral("Unable to query the Keychain");

		return IMasterKeySource::KS_FAILED;
	}

	CFDictionarySetValue(queryRef, kSecReturnData, kCFBooleanTrue);
	CFDictionarySetValue(queryRef, kSecMatchLimit, kSecMatchLimitOne);

	CFTypeRef resultRef = nullptr;
	const OSStatus status = SecItemCopyMatching(queryRef, &resultRef);
	CFRelease(queryRef);

	if (status == errSecItemNotFound){
		return IMasterKeySource::KS_MISSING;
	}

	if (status != errSecSuccess || resultRef == nullptr || CFGetTypeID(resultRef) != CFDataGetTypeID()){
		if (resultRef != nullptr){
			CFRelease(resultRef);
		}

		// A locked Keychain or a denied access is no missing key
		errorMessage = QStringLiteral("Unable to read the master key from the Keychain: %1").arg(GetKeychainErrorText(status));

		return IMasterKeySource::KS_FAILED;
	}

	CFDataRef dataRef = static_cast<CFDataRef>(resultRef);
	key = QByteArray(reinterpret_cast<const char*>(CFDataGetBytePtr(dataRef)), int(CFDataGetLength(dataRef)));
	CFRelease(resultRef);

	return IMasterKeySource::KS_AVAILABLE;
}


bool StoreInKeychain(const QString& service, const QString& account, const QByteArray& key, QString& errorMessage)
{
	CFMutableDictionaryRef queryRef = CreateKeychainQuery(service, account);
	if (queryRef == nullptr){
		errorMessage = QStringLiteral("Unable to write to the Keychain");

		return false;
	}

	CFDataRef dataRef = CFDataCreate(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(key.constData()), CFIndex(key.size()));
	CFStringRef labelRef = QStringLiteral("ImtCore master key").toCFString();
	CFDictionarySetValue(queryRef, kSecValueData, dataRef);
	CFDictionarySetValue(queryRef, kSecAttrLabel, labelRef);
	// Not part of backups or migrations to another device: the key stays on this machine
	CFDictionarySetValue(queryRef, kSecAttrAccessible, kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly);

	const OSStatus status = SecItemAdd(queryRef, nullptr);
	CFRelease(dataRef);
	CFRelease(labelRef);
	CFRelease(queryRef);

	if (status == errSecDuplicateItem){
		errorMessage = QStringLiteral("The Keychain holds a master key already");

		return false;
	}

	if (status != errSecSuccess){
		errorMessage = QStringLiteral("Unable to write the master key to the Keychain: %1").arg(GetKeychainErrorText(status));

		return false;
	}

	return true;
}



bool ReplaceInKeychain(const QString& service, const QString& account, const QByteArray& key, QString& errorMessage)
{
	CFMutableDictionaryRef queryRef = CreateKeychainQuery(service, account);
	CFMutableDictionaryRef changesRef = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
	if (queryRef == nullptr || changesRef == nullptr){
		if (queryRef != nullptr){
			CFRelease(queryRef);
		}
		if (changesRef != nullptr){
			CFRelease(changesRef);
		}

		errorMessage = QStringLiteral("Unable to write to the Keychain");

		return false;
	}

	CFDataRef dataRef = CFDataCreate(kCFAllocatorDefault, reinterpret_cast<const UInt8*>(key.constData()), CFIndex(key.size()));
	CFDictionarySetValue(changesRef, kSecValueData, dataRef);

	// One item changes its value in one step: there is never a moment without a key
	const OSStatus status = SecItemUpdate(queryRef, changesRef);
	CFRelease(dataRef);
	CFRelease(changesRef);
	CFRelease(queryRef);

	if (status != errSecSuccess){
		errorMessage = QStringLiteral("Unable to replace the master key in the Keychain: %1").arg(GetKeychainErrorText(status));

		return false;
	}

	return true;
}

#endif


} // namespace


// reimplemented (IMasterKeySource)

IMasterKeySource::KeyState CPlatformMasterKeySourceComp::LoadMasterKey(QByteArray& key, QString& errorMessage) const
{
#if defined(Q_OS_WIN)
	const QString filePath = GetKeyFilePath();
	if (filePath.isEmpty()){
		errorMessage = QStringLiteral("No key file is configured");

		return KS_FAILED;
	}

	return LoadKeyFile(filePath, true, key, errorMessage);
#elif defined(Q_OS_DARWIN)
	KeyState retVal = LoadFromKeychain(*m_keychainServiceAttrPtr, QString::fromUtf8(*m_keyNameAttrPtr), key, errorMessage);
	if (retVal == KS_AVAILABLE && key.size() != KEY_SIZE){
		Wipe(key);
		errorMessage = QStringLiteral("The master key in the Keychain is damaged (expected %1 bytes)").arg(int(KEY_SIZE));
		retVal = KS_FAILED;
	}

	return retVal;
#else
	const QString credentialsDirectory = GetCredentialsDirectory();
	const KeyState credentialState = LoadSystemdCredential(credentialsDirectory, QString::fromUtf8(*m_keyNameAttrPtr), key, errorMessage);
	if (credentialState != KS_MISSING){
		return credentialState;
	}

	const QString filePath = GetLinuxKeyFilePath(errorMessage);
	if (filePath.isEmpty()){
		return KS_FAILED;
	}

	return LoadKeyFile(filePath, false, key, errorMessage);
#endif
}


bool CPlatformMasterKeySourceComp::CreateMasterKey(QByteArray& key, QString& errorMessage)
{
	QByteArray newKey;
	if (!CreateRandomKey(newKey, errorMessage)){
		return false;
	}

	if (!StoreMasterKey(newKey, errorMessage)){
		Wipe(newKey);

		return false;
	}

	key = newKey;
	Wipe(newKey);

	return true;
}


bool CPlatformMasterKeySourceComp::StoreMasterKey(const QByteArray& key, QString& errorMessage)
{
	if (key.size() != KEY_SIZE){
		errorMessage = QStringLiteral("A master key has %1 bytes").arg(int(KEY_SIZE));

		return false;
	}

#if defined(Q_OS_WIN)
	const QString filePath = GetKeyFilePath();
	if (filePath.isEmpty()){
		errorMessage = QStringLiteral("No key file is configured");

		return false;
	}

	return WriteKeyFile(filePath, key, true, *m_isMachineScopeAttrPtr, false, errorMessage);
#elif defined(Q_OS_DARWIN)
	return StoreInKeychain(*m_keychainServiceAttrPtr, QString::fromUtf8(*m_keyNameAttrPtr), key, errorMessage);
#else
	// A credential is created by the administrator (systemd-creds), never by the application
	const QString credentialsDirectory = GetCredentialsDirectory();
	if (!credentialsDirectory.isEmpty() && QFile::exists(credentialsDirectory + QLatin1Char('/') + QString::fromUtf8(*m_keyNameAttrPtr))){
		errorMessage = QStringLiteral("The systemd credential holds a master key already");

		return false;
	}

	const QString filePath = GetLinuxKeyFilePath(errorMessage);
	if (filePath.isEmpty()){
		return false;
	}

	return WriteKeyFile(filePath, key, false, false, false, errorMessage);
#endif
}


bool CPlatformMasterKeySourceComp::ReplaceMasterKey(const QByteArray& key, QString& errorMessage)
{
	if (key.size() != KEY_SIZE){
		errorMessage = QStringLiteral("A master key has %1 bytes").arg(int(KEY_SIZE));

		return false;
	}

#if defined(Q_OS_WIN)
	const QString filePath = GetKeyFilePath();
	if (filePath.isEmpty()){
		errorMessage = QStringLiteral("No key file is configured");

		return false;
	}

	return WriteKeyFile(filePath, key, true, *m_isMachineScopeAttrPtr, true, errorMessage);
#elif defined(Q_OS_DARWIN)
	return ReplaceInKeychain(*m_keychainServiceAttrPtr, QString::fromUtf8(*m_keyNameAttrPtr), key, errorMessage);
#else
	const QString credentialsDirectory = GetCredentialsDirectory();
	if (!credentialsDirectory.isEmpty() && QFile::exists(credentialsDirectory + QLatin1Char('/') + QString::fromUtf8(*m_keyNameAttrPtr))){
		errorMessage = QStringLiteral("A systemd credential is replaced by the administrator with systemd-creds");

		return false;
	}

	const QString filePath = GetLinuxKeyFilePath(errorMessage);
	if (filePath.isEmpty()){
		return false;
	}

	return WriteKeyFile(filePath, key, false, false, true, errorMessage);
#endif
}


QString CPlatformMasterKeySourceComp::GetProtectionName() const
{
#if defined(Q_OS_WIN)
	return QStringLiteral("Windows DPAPI");
#elif defined(Q_OS_DARWIN)
	return QStringLiteral("Keychain");
#else
	const QString credentialsDirectory = GetCredentialsDirectory();
	if (!credentialsDirectory.isEmpty() && QFile::exists(credentialsDirectory + QLatin1Char('/') + QString::fromUtf8(*m_keyNameAttrPtr))){
		return QStringLiteral("systemd credential");
	}

	return QStringLiteral("Key file");
#endif
}


// public static methods

IMasterKeySource::KeyState CPlatformMasterKeySourceComp::LoadKeyFile(const QString& filePath, bool isProtected, QByteArray& key, QString& errorMessage)
{
	QFile file(filePath);
	if (!file.exists()){
		return KS_MISSING;
	}

	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to read the key file '%1'").arg(filePath);

		return KS_FAILED;
	}

	// A protected key is a few hundred bytes; anything much larger is no key file
	QByteArray content = file.read(64 * 1024);
	file.close();

	if (isProtected){
#if defined(Q_OS_WIN)
		QByteArray plain;
		const bool isUnprotected = UnprotectWithDpapi(content, plain);
		Wipe(content);
		if (!isUnprotected){
			errorMessage = QStringLiteral("The key file '%1' cannot be decrypted by this account (Windows DPAPI)").arg(filePath);

			return KS_FAILED;
		}

		content = plain;
		Wipe(plain);
#else
		Wipe(content);
		errorMessage = QStringLiteral("Protected key files are supported on Windows only");

		return KS_FAILED;
#endif
	}

	if (content.size() != KEY_SIZE){
		Wipe(content);
		// A damaged key must not be replaced: the secrets encrypted with it would be lost
		errorMessage = QStringLiteral("The key file '%1' is damaged (expected %2 bytes)").arg(filePath).arg(int(KEY_SIZE));

		return KS_FAILED;
	}

	key = content;
	Wipe(content);

	return KS_AVAILABLE;
}


bool CPlatformMasterKeySourceComp::CreateKeyFile(const QString& filePath, bool isProtected, bool isMachineScope, QByteArray& key, QString& errorMessage)
{
	QByteArray newKey;
	if (!CreateRandomKey(newKey, errorMessage)){
		return false;
	}

	if (!WriteKeyFile(filePath, newKey, isProtected, isMachineScope, false, errorMessage)){
		Wipe(newKey);

		return false;
	}

	key = newKey;
	Wipe(newKey);

	return true;
}


bool CPlatformMasterKeySourceComp::WriteKeyFile(const QString& filePath, const QByteArray& key, bool isProtected, bool isMachineScope, bool isReplacing, QString& errorMessage)
{
	if (key.size() != KEY_SIZE){
		errorMessage = QStringLiteral("A master key has %1 bytes").arg(int(KEY_SIZE));

		return false;
	}

	if (!QDir().mkpath(QFileInfo(filePath).absolutePath())){
		errorMessage = QStringLiteral("Unable to create the folder of the key file '%1'").arg(filePath);

		return false;
	}

	// Several processes may create or replace the same key file: the check and the write are one step
	QLockFile lockFile(filePath + QStringLiteral(".lock"));
	if (!lockFile.tryLock(10000)){
		errorMessage = QStringLiteral("The key file '%1' is locked by another process").arg(filePath);

		return false;
	}

	const bool exists = QFile::exists(filePath);
	if (!isReplacing && exists){
		errorMessage = QStringLiteral("The key file '%1' exists already").arg(filePath);

		return false;
	}

	if (isReplacing && !exists){
		errorMessage = QStringLiteral("There is no key file '%1' to replace").arg(filePath);

		return false;
	}

	QByteArray content;
	if (isProtected){
#if defined(Q_OS_WIN)
		if (!ProtectWithDpapi(key, isMachineScope, content)){
			errorMessage = QStringLiteral("Unable to protect the master key (Windows DPAPI)");

			return false;
		}
#else
		Q_UNUSED(isMachineScope);
		errorMessage = QStringLiteral("Protected key files are supported on Windows only");

		return false;
#endif
	}
	else{
		content = key;
	}

	// Written to a temporary file first and renamed: there is never a half written or missing key
	QSaveFile saveFile(filePath);
	if (!saveFile.open(QIODevice::WriteOnly)){
		Wipe(content);
		errorMessage = QStringLiteral("Unable to write the key file '%1'").arg(filePath);

		return false;
	}

	saveFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	const bool isWritten = saveFile.write(content) == content.size() && saveFile.commit();
	Wipe(content);
	if (!isWritten){
		errorMessage = QStringLiteral("Unable to write the key file '%1'").arg(filePath);

		return false;
	}

	QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

	return true;
}


IMasterKeySource::KeyState CPlatformMasterKeySourceComp::LoadSystemdCredential(const QString& credentialsDirectory, const QString& name, QByteArray& key, QString& errorMessage)
{
	if (credentialsDirectory.isEmpty() || name.isEmpty()){
		return KS_MISSING;
	}

	const QString filePath = credentialsDirectory + QLatin1Char('/') + name;
	if (!QFile::exists(filePath)){
		return KS_MISSING;
	}

	QByteArray content;
	const KeyState state = LoadKeyFile(filePath, false, content, errorMessage);
	if (state != KS_AVAILABLE){
		if (state == KS_FAILED){
			errorMessage = QStringLiteral("The systemd credential '%1' is not a master key of %2 bytes").arg(name).arg(int(KEY_SIZE));
		}

		return KS_FAILED;
	}

	key = content;
	Wipe(content);

	return KS_AVAILABLE;
}


// protected methods

QString CPlatformMasterKeySourceComp::GetKeyFilePath() const
{
	if (m_keyFileParamCompPtr.IsValid()){
		const QString path = m_keyFileParamCompPtr->GetPath();
		if (!path.isEmpty()){
			return path;
		}
	}

	return *m_keyFilePathAttrPtr;
}


QString CPlatformMasterKeySourceComp::GetLinuxKeyFilePath(QString& errorMessage) const
{
	if (!*m_allowPlainKeyFileAttrPtr){
		errorMessage = QStringLiteral("The systemd credential '%1' is not available and a key file is not allowed").arg(QString::fromUtf8(*m_keyNameAttrPtr));

		return QString();
	}

	const QString filePath = GetKeyFilePath();
	if (filePath.isEmpty()){
		errorMessage = QStringLiteral("No systemd credential and no key file is configured");
	}

	return filePath;
}


QString CPlatformMasterKeySourceComp::GetCredentialsDirectory() const
{
	return QString::fromLocal8Bit(qgetenv("CREDENTIALS_DIRECTORY"));
}


} // namespace imtcrypt


