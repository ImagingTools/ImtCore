// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CFileSecretStoreComp.h>


// STL includes
#include <limits>

// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QLockFile>
#include <QtCore/QSaveFile>

// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/rand.h>

// ImtCore includes
#include <imtcrypt/CAuthenticatedEncryption.h>
#include <imtcrypt/CMasterKeyRecovery.h>


namespace imtcrypt
{


namespace
{


const char s_format[] = "ImtCoreSecretStore";
const int s_formatVersion = 1;
const int s_maxFileSize = 16 * 1024 * 1024;
const int s_lockTimeoutMs = 10000;


void Wipe(QByteArray& data)
{
	if (!data.isEmpty()){
		OPENSSL_cleanse(data.data(), size_t(data.size()));
	}

	data.clear();
}


struct Entry
{
	int version = 0;
	QByteArray keyId;
	QByteArray wrappedKey;
	QByteArray value;
};


bool ParseEntry(const QJsonValue& jsonValue, Entry& entry)
{
	if (!jsonValue.isObject()){
		return false;
	}

	const QJsonObject object = jsonValue.toObject();
	entry.version = object.value(QStringLiteral("version")).toInt(0);
	entry.keyId = object.value(QStringLiteral("keyId")).toString().toLatin1();
	const QByteArray::FromBase64Result wrappedKey = QByteArray::fromBase64Encoding(object.value(QStringLiteral("wrappedKey")).toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
	const QByteArray::FromBase64Result value = QByteArray::fromBase64Encoding(object.value(QStringLiteral("value")).toString().toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
	if (entry.version <= 0 || entry.keyId.isEmpty() || !wrappedKey || !value || wrappedKey.decoded.isEmpty() || value.decoded.isEmpty()){
		return false;
	}

	entry.wrappedKey = wrappedKey.decoded;
	entry.value = value.decoded;

	return true;
}


} // namespace


// reimplemented (ISecretStore)

ISecretStore::ReadResult CFileSecretStoreComp::GetSecret(const QByteArray& name, QByteArray& secret) const
{
	if (!IsValidName(name)){
		return RR_NOT_FOUND;
	}

	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		SendErrorMessage(0, QStringLiteral("No file is configured for the secret store"), "CFileSecretStoreComp");

		return RR_UNAVAILABLE;
	}

	QMutexLocker locker(&m_mutex);

	FinishPendingRotation(filePath);

	QJsonObject entries;
	QString errorMessage;
	if (!LoadEntries(filePath, entries, errorMessage)){
		locker.unlock();
		SendErrorMessage(0, errorMessage, "CFileSecretStoreComp");

		return RR_UNAVAILABLE;
	}

	const QString key = QString::fromLatin1(name);
	if (!entries.contains(key)){
		return RR_NOT_FOUND;
	}

	Entry entry;
	if (!ParseEntry(entries.value(key), entry)){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("The stored secret '%1' is damaged").arg(key), "CFileSecretStoreComp");

		return RR_UNAVAILABLE;
	}

	QString keyError;
	if (m_keyWrapperCompPtr->GetKeyState(&keyError) != IKeyWrapper::KS_AVAILABLE){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("The master key of the secret store is not available: %1").arg(keyError), "CFileSecretStoreComp");

		return RR_UNAVAILABLE;
	}

	const QByteArray currentKeyId = m_keyWrapperCompPtr->GetKeyId();
	if (entry.keyId != currentKeyId){
		locker.unlock();
		SendErrorMessage(
					0,
					QStringLiteral("The secret '%1' was encrypted with the master key %2, the current one is %3")
								.arg(key, QString::fromLatin1(entry.keyId), QString::fromLatin1(currentKeyId)),
					"CFileSecretStoreComp");

		return RR_UNAVAILABLE;
	}

	QByteArray dataKey;
	if (!m_keyWrapperCompPtr->UnwrapKey(entry.wrappedKey, GetDataKeyContext(name), dataKey)){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("The key of the secret '%1' cannot be decrypted").arg(key), "CFileSecretStoreComp");

		return RR_UNAVAILABLE;
	}

	QByteArray plain;
	const bool isDecrypted = CAuthenticatedEncryption::Decrypt(dataKey, entry.value, GetValueContext(name, entry.version), plain);
	Wipe(dataKey);
	if (!isDecrypted){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("The secret '%1' cannot be decrypted").arg(key), "CFileSecretStoreComp");

		return RR_UNAVAILABLE;
	}

	secret = plain;
	Wipe(plain);

	return RR_FOUND;
}


bool CFileSecretStoreComp::SetSecret(const QByteArray& name, const QByteArray& secret)
{
	return WriteSecret(name, secret, false);
}


bool CFileSecretStoreComp::AddSecret(const QByteArray& name, const QByteArray& secret)
{
	return WriteSecret(name, secret, true);
}


bool CFileSecretStoreComp::WriteSecret(const QByteArray& name, const QByteArray& secret, bool onlyIfMissing)
{
	if (!IsValidName(name)){
		SendErrorMessage(0, QStringLiteral("'%1' is no valid name of a secret").arg(QString::fromLatin1(name.left(140))), "CFileSecretStoreComp");

		return false;
	}

	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		SendErrorMessage(0, QStringLiteral("No file is configured for the secret store"), "CFileSecretStoreComp");

		return false;
	}

	QMutexLocker locker(&m_mutex);

	FinishPendingRotation(filePath);

	if (!QDir().mkpath(QFileInfo(filePath).absolutePath())){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("Unable to create the folder of the secret store '%1'").arg(filePath), "CFileSecretStoreComp");

		return false;
	}

	QLockFile lockFile(filePath + QStringLiteral(".lock"));
	if (!lockFile.tryLock(s_lockTimeoutMs)){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("The secret store '%1' is locked by another process").arg(filePath), "CFileSecretStoreComp");

		return false;
	}

	QJsonObject entries;
	QString errorMessage;
	if (!LoadEntries(filePath, entries, errorMessage)){
		locker.unlock();
		SendErrorMessage(0, errorMessage, "CFileSecretStoreComp");

		return false;
	}

	if (onlyIfMissing && entries.contains(QString::fromLatin1(name))){
		return false;
	}

	QByteArray keyId;
	if (!PrepareKeyForWrite(entries, keyId, errorMessage)){
		locker.unlock();
		SendErrorMessage(0, errorMessage, "CFileSecretStoreComp");

		return false;
	}

	const QString key = QString::fromLatin1(name);
	int version = 1;
	if (entries.contains(key)){
		const int storedVersion = entries.value(key).toObject().value(QStringLiteral("version")).toInt(0);
		if (storedVersion == std::numeric_limits<int>::max()){
			locker.unlock();
			SendErrorMessage(0, QStringLiteral("The version of the secret '%1' cannot be increased").arg(key), "CFileSecretStoreComp");

			return false;
		}

		version = storedVersion + 1;
		if (version <= 1){
			version = 1;
		}
	}

	QByteArray dataKey(CAuthenticatedEncryption::KEY_SIZE, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(dataKey.data()), CAuthenticatedEncryption::KEY_SIZE) != 1){
		Wipe(dataKey);
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("No random bytes for the key of a secret"), "CFileSecretStoreComp");

		return false;
	}

	QByteArray wrappedKey;
	const QByteArray value = CAuthenticatedEncryption::Encrypt(dataKey, secret, GetValueContext(name, version));
	const bool isWrapped = m_keyWrapperCompPtr->WrapKey(dataKey, GetDataKeyContext(name), wrappedKey);
	Wipe(dataKey);
	if (value.isEmpty() || !isWrapped){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("The secret '%1' cannot be encrypted").arg(key), "CFileSecretStoreComp");

		return false;
	}

	QJsonObject entry;
	entry.insert(QStringLiteral("version"), version);
	entry.insert(QStringLiteral("keyId"), QString::fromLatin1(keyId));
	entry.insert(QStringLiteral("wrappedKey"), QString::fromLatin1(wrappedKey.toBase64()));
	entry.insert(QStringLiteral("value"), QString::fromLatin1(value.toBase64()));
	entry.insert(QStringLiteral("updated"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
	entries.insert(key, entry);

	if (!SaveEntries(filePath, entries, errorMessage)){
		locker.unlock();
		SendErrorMessage(0, errorMessage, "CFileSecretStoreComp");

		return false;
	}

	return true;
}


bool CFileSecretStoreComp::RemoveSecret(const QByteArray& name)
{
	if (!IsValidName(name)){
		return true;
	}

	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		SendErrorMessage(0, QStringLiteral("No file is configured for the secret store"), "CFileSecretStoreComp");

		return false;
	}

	QMutexLocker locker(&m_mutex);

	FinishPendingRotation(filePath);

	if (!QFile::exists(filePath)){
		return true;
	}

	QLockFile lockFile(filePath + QStringLiteral(".lock"));
	if (!lockFile.tryLock(s_lockTimeoutMs)){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("The secret store '%1' is locked by another process").arg(filePath), "CFileSecretStoreComp");

		return false;
	}

	QJsonObject entries;
	QString errorMessage;
	if (!LoadEntries(filePath, entries, errorMessage)){
		locker.unlock();
		SendErrorMessage(0, errorMessage, "CFileSecretStoreComp");

		return false;
	}

	const QString key = QString::fromLatin1(name);
	if (!entries.contains(key)){
		return true;
	}

	entries.remove(key);
	if (!SaveEntries(filePath, entries, errorMessage)){
		locker.unlock();
		SendErrorMessage(0, errorMessage, "CFileSecretStoreComp");

		return false;
	}

	return true;
}


QByteArrayList CFileSecretStoreComp::GetSecretNames(bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		return QByteArrayList();
	}

	QMutexLocker locker(&m_mutex);

	FinishPendingRotation(filePath);

	QJsonObject entries;
	QString errorMessage;
	if (!LoadEntries(filePath, entries, errorMessage)){
		locker.unlock();
		SendErrorMessage(0, errorMessage, "CFileSecretStoreComp");

		return QByteArrayList();
	}

	QByteArrayList retVal;
	const QStringList keys = entries.keys();
	for (const QString& key : keys){
		retVal.append(key.toLatin1());
	}

	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	return retVal;
}


// reimplemented (ISecretStoreMaintenance)

ISecretStoreMaintenance::Status CFileSecretStoreComp::GetStatus() const
{
	Status retVal;
	retVal.keyProtection = m_keyWrapperCompPtr->GetProtectionName();

	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		retVal.problem = QStringLiteral("No file is configured for the secret store");

		return retVal;
	}

	QMutexLocker locker(&m_mutex);

	FinishPendingRotation(filePath);

	QJsonObject entries;
	if (!LoadEntries(filePath, entries, retVal.problem)){
		return retVal;
	}

	retVal.isReadable = true;
	retVal.secretCount = entries.count();

	QString keyError;
	const IKeyWrapper::KeyState keyState = m_keyWrapperCompPtr->GetKeyState(&keyError);
	retVal.isKeyAvailable = keyState == IKeyWrapper::KS_AVAILABLE;
	retVal.isKeyMissing = keyState == IKeyWrapper::KS_MISSING;
	if (retVal.isKeyAvailable){
		retVal.keyId = m_keyWrapperCompPtr->GetKeyId();
	}

	for (QJsonObject::const_iterator iter = entries.constBegin(); iter != entries.constEnd(); ++iter){
		const QByteArray storedKeyId = iter.value().toObject().value(QStringLiteral("keyId")).toString().toLatin1();
		if (storedKeyId != retVal.keyId && !retVal.foreignKeyIds.contains(storedKeyId)){
			retVal.foreignKeyIds.append(storedKeyId);
		}
	}

	if (keyState == IKeyWrapper::KS_FAILED){
		retVal.problem = QStringLiteral("The master key is not available: %1").arg(keyError);
	}
	else if (retVal.isKeyMissing && retVal.secretCount > 0){
		retVal.problem = QStringLiteral("The master key is missing; restore it from a recovery file");
	}
	else if (!retVal.foreignKeyIds.isEmpty()){
		retVal.problem = QStringLiteral("Secrets were encrypted with another master key (%1)").arg(QString::fromLatin1(retVal.foreignKeyIds.join(", ")));
	}

	return retVal;
}


bool CFileSecretStoreComp::ExportRecovery(const QByteArray& passphrase, QByteArray& recoveryDocument, QString& errorMessage) const
{
	QMutexLocker locker(&m_mutex);

	QByteArray masterKey;
	if (!m_keyWrapperCompPtr->ExportKey(masterKey, errorMessage)){
		return false;
	}

	recoveryDocument = CMasterKeyRecovery::CreateRecoveryDocument(masterKey, passphrase, errorMessage);
	Wipe(masterKey);
	if (recoveryDocument.isEmpty()){
		return false;
	}

	locker.unlock();
	SendInfoMessage(0, QStringLiteral("A recovery file of the master key %1 was created").arg(QString::fromLatin1(m_keyWrapperCompPtr->GetKeyId())), "CFileSecretStoreComp");

	return true;
}


bool CFileSecretStoreComp::ImportRecovery(const QByteArray& recoveryDocument, const QByteArray& passphrase, QString& errorMessage)
{
	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		errorMessage = QStringLiteral("No file is configured for the secret store");

		return false;
	}

	QByteArray masterKey;
	QByteArray keyId;
	if (!CMasterKeyRecovery::OpenRecoveryDocument(recoveryDocument, passphrase, masterKey, keyId, errorMessage)){
		return false;
	}

	QMutexLocker locker(&m_mutex);

	QJsonObject entries;
	if (!LoadEntries(filePath, entries, errorMessage)){
		Wipe(masterKey);

		return false;
	}

	// Only the key the stored secrets were made with: any other one would replace nothing and block the store
	for (QJsonObject::const_iterator iter = entries.constBegin(); iter != entries.constEnd(); ++iter){
		const QByteArray storedKeyId = iter.value().toObject().value(QStringLiteral("keyId")).toString().toLatin1();
		if (storedKeyId != keyId){
			Wipe(masterKey);
			errorMessage = QStringLiteral("The recovery file holds the master key %1, the secret '%2' was encrypted with %3")
						.arg(QString::fromLatin1(keyId), iter.key(), QString::fromLatin1(storedKeyId));

			return false;
		}
	}

	const bool isImported = m_keyWrapperCompPtr->ImportKey(masterKey, errorMessage);
	Wipe(masterKey);
	if (!isImported){
		return false;
	}

	locker.unlock();
	SendInfoMessage(0, QStringLiteral("The master key %1 was restored from a recovery file").arg(QString::fromLatin1(keyId)), "CFileSecretStoreComp");

	return true;
}


bool CFileSecretStoreComp::RotateMasterKey(QByteArray& newKeyId, QString& errorMessage)
{
	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		errorMessage = QStringLiteral("No file is configured for the secret store");

		return false;
	}

	QMutexLocker locker(&m_mutex);

	FinishPendingRotation(filePath);

	QLockFile lockFile(filePath + QStringLiteral(".lock"));
	if (!lockFile.tryLock(s_lockTimeoutMs)){
		errorMessage = QStringLiteral("The secret store '%1' is locked by another process").arg(filePath);

		return false;
	}

	QJsonObject entries;
	if (!LoadEntries(filePath, entries, errorMessage)){
		return false;
	}

	QString keyError;
	if (m_keyWrapperCompPtr->GetKeyState(&keyError) != IKeyWrapper::KS_AVAILABLE){
		errorMessage = QStringLiteral("The master key is not available: %1").arg(keyError);

		return false;
	}

	const QByteArray currentKeyId = m_keyWrapperCompPtr->GetKeyId();
	QByteArray pendingKeyId;
	if (!m_keyWrapperCompPtr->CreatePendingKey(pendingKeyId, errorMessage)){
		return false;
	}

	// Every data key is unwrapped with the current key and wrapped with the new one; one failure stops all
	QJsonObject rotatedEntries;
	for (QJsonObject::const_iterator iter = entries.constBegin(); iter != entries.constEnd(); ++iter){
		const QByteArray name = iter.key().toLatin1();
		Entry entry;
		if (!ParseEntry(iter.value(), entry) || entry.keyId != currentKeyId){
			m_keyWrapperCompPtr->DiscardPendingKey();
			errorMessage = QStringLiteral("The secret '%1' cannot be read with the current master key").arg(iter.key());

			return false;
		}

		QByteArray dataKey;
		QByteArray wrappedKey;
		const bool isRewrapped =
					m_keyWrapperCompPtr->UnwrapKey(entry.wrappedKey, GetDataKeyContext(name), dataKey) &&
					m_keyWrapperCompPtr->WrapKeyWithPendingKey(dataKey, GetDataKeyContext(name), wrappedKey);
		Wipe(dataKey);
		if (!isRewrapped){
			m_keyWrapperCompPtr->DiscardPendingKey();
			errorMessage = QStringLiteral("The key of the secret '%1' cannot be wrapped again").arg(iter.key());

			return false;
		}

		QJsonObject rotatedEntry = iter.value().toObject();
		rotatedEntry.insert(QStringLiteral("keyId"), QString::fromLatin1(pendingKeyId));
		rotatedEntry.insert(QStringLiteral("wrappedKey"), QString::fromLatin1(wrappedKey.toBase64()));
		rotatedEntries.insert(iter.key(), rotatedEntry);
	}

	// 1. The journal: the store under the new key, before the key is kept anywhere
	const QString journalPath = GetRotationJournalPath(filePath);
	if (!SaveEntries(journalPath, rotatedEntries, errorMessage)){
		m_keyWrapperCompPtr->DiscardPendingKey();
		QFile::remove(journalPath);

		return false;
	}

	// 2. The new key replaces the old one. After a failure the key that is current now decides
	if (!m_keyWrapperCompPtr->CommitPendingKey(errorMessage)){
		const QByteArray keyIdAfterCommit = m_keyWrapperCompPtr->GetKeyId();
		if (keyIdAfterCommit == currentKeyId){
			m_keyWrapperCompPtr->DiscardPendingKey();
			QFile::remove(journalPath);

			return false;
		}

		if (keyIdAfterCommit != pendingKeyId){
			// Neither key is known to be current (e.g. the token went away during the commit): the journal stays,
			// and FinishPendingRotation() decides once the current key can be read again
			locker.unlock();
			SendErrorMessage(0, QStringLiteral("The rotation of the master key is not finished: %1").arg(errorMessage), "CFileSecretStoreComp");

			return false;
		}

		// The new key is current despite the error
		errorMessage.clear();
	}

	// 3. The store follows. If this fails, the journal finishes it on the next use
	if (!SaveEntries(filePath, rotatedEntries, errorMessage)){
		locker.unlock();
		SendErrorMessage(0, QStringLiteral("The rotation of the master key is not finished: %1").arg(errorMessage), "CFileSecretStoreComp");

		return false;
	}

	QFile::remove(journalPath);
	newKeyId = pendingKeyId;

	locker.unlock();
	SendInfoMessage(
				0,
				QStringLiteral("The master key %1 was replaced by %2 (%3 secrets); export a new recovery file")
							.arg(QString::fromLatin1(currentKeyId), QString::fromLatin1(pendingKeyId))
							.arg(rotatedEntries.count()),
				"CFileSecretStoreComp");

	return true;
}


// public static methods

bool CFileSecretStoreComp::IsValidName(const QByteArray& name)
{
	if (name.isEmpty() || name.size() > 128){
		return false;
	}

	for (const char c : name){
		const bool isAllowed =
					(c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
					c == '.' || c == '_' || c == '-' || c == '/';
		if (!isAllowed){
			return false;
		}
	}

	return true;
}


// protected methods

QString CFileSecretStoreComp::GetFilePath() const
{
	if (m_fileNameParamCompPtr.IsValid()){
		const QString path = m_fileNameParamCompPtr->GetPath();
		if (!path.isEmpty()){
			return path;
		}
	}

	return *m_filePathAttrPtr;
}


// private methods

bool CFileSecretStoreComp::LoadEntries(const QString& filePath, QJsonObject& entries, QString& errorMessage) const
{
	entries = QJsonObject();

	QFile file(filePath);
	if (!file.exists()){
		return true;
	}

	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to read the secret store '%1'").arg(filePath);

		return false;
	}

	if (file.size() > s_maxFileSize){
		errorMessage = QStringLiteral("The secret store '%1' is too large").arg(filePath);

		return false;
	}

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
	if (parseError.error != QJsonParseError::NoError || !document.isObject()){
		errorMessage = QStringLiteral("The secret store '%1' is damaged").arg(filePath);

		return false;
	}

	const QJsonObject root = document.object();
	if (root.value(QStringLiteral("format")).toString() != QLatin1String(s_format) || !root.value(QStringLiteral("secrets")).isObject()){
		errorMessage = QStringLiteral("'%1' is no secret store").arg(filePath);

		return false;
	}

	const int version = root.value(QStringLiteral("version")).toInt(0);
	if (version != s_formatVersion){
		errorMessage = QStringLiteral("The secret store '%1' has the unknown version %2").arg(filePath).arg(version);

		return false;
	}

	entries = root.value(QStringLiteral("secrets")).toObject();

	return true;
}


bool CFileSecretStoreComp::SaveEntries(const QString& filePath, const QJsonObject& entries, QString& errorMessage) const
{
	QJsonObject root;
	root.insert(QStringLiteral("format"), QLatin1String(s_format));
	root.insert(QStringLiteral("version"), s_formatVersion);
	root.insert(QStringLiteral("secrets"), entries);

	// A larger store could not be loaded again
	const QByteArray content = QJsonDocument(root).toJson(QJsonDocument::Indented);
	if (content.size() > s_maxFileSize){
		errorMessage = QStringLiteral("The secret store '%1' would become too large").arg(filePath);

		return false;
	}

	// Written to a temporary file first, so a failure never leaves a half written store
	QSaveFile saveFile(filePath);
	if (!saveFile.open(QIODevice::WriteOnly)){
		errorMessage = QStringLiteral("Unable to write the secret store '%1'").arg(filePath);

		return false;
	}

	saveFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	if (saveFile.write(content) != content.size() || !saveFile.commit()){
		errorMessage = QStringLiteral("Unable to write the secret store '%1'").arg(filePath);

		return false;
	}

	QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

	return true;
}


bool CFileSecretStoreComp::PrepareKeyForWrite(const QJsonObject& entries, QByteArray& keyId, QString& errorMessage)
{
	QString keyError;
	const IKeyWrapper::KeyState state = m_keyWrapperCompPtr->GetKeyState(&keyError);
	if (state == IKeyWrapper::KS_FAILED){
		errorMessage = QStringLiteral("The master key of the secret store is not available: %1").arg(keyError);

		return false;
	}

	if (state == IKeyWrapper::KS_MISSING){
		// A new key for stored entries would leave them unreadable for ever
		if (!entries.isEmpty()){
			errorMessage = QStringLiteral("The master key of the secret store is missing; the stored secrets cannot be read without it");

			return false;
		}

		if (!m_keyWrapperCompPtr->CreateKey(keyError)){
			errorMessage = QStringLiteral("Unable to create the master key of the secret store: %1").arg(keyError);

			return false;
		}
	}

	keyId = m_keyWrapperCompPtr->GetKeyId();
	if (keyId.isEmpty()){
		errorMessage = QStringLiteral("The master key of the secret store is not available");

		return false;
	}

	// All entries of the store are made with one master key: a mix would hide a lost key
	for (QJsonObject::const_iterator iter = entries.constBegin(); iter != entries.constEnd(); ++iter){
		const QByteArray storedKeyId = iter.value().toObject().value(QStringLiteral("keyId")).toString().toLatin1();
		if (storedKeyId != keyId){
			errorMessage = QStringLiteral("The secret '%1' was encrypted with the master key %2, the current one is %3")
						.arg(iter.key(), QString::fromLatin1(storedKeyId), QString::fromLatin1(keyId));

			return false;
		}
	}

	return true;
}


void CFileSecretStoreComp::FinishPendingRotation(const QString& filePath) const
{
	const QString journalPath = GetRotationJournalPath(filePath);
	if (!QFile::exists(journalPath)){
		return;
	}

	QLockFile lockFile(filePath + QStringLiteral(".lock"));
	if (!lockFile.tryLock(s_lockTimeoutMs) || !QFile::exists(journalPath)){
		return;
	}

	QJsonObject journalEntries;
	QString errorMessage;
	if (!LoadEntries(journalPath, journalEntries, errorMessage)){
		SendErrorMessage(0, QStringLiteral("The journal of a rotation of the master key cannot be read: %1").arg(errorMessage), "CFileSecretStoreComp");

		return;
	}

	QString keyError;
	if (m_keyWrapperCompPtr->GetKeyState(&keyError) != IKeyWrapper::KS_AVAILABLE){
		// Decided once the key can be read
		return;
	}

	const QByteArray currentKeyId = m_keyWrapperCompPtr->GetKeyId();
	bool isMadeWithCurrentKey = true;
	for (QJsonObject::const_iterator iter = journalEntries.constBegin(); iter != journalEntries.constEnd(); ++iter){
		if (iter.value().toObject().value(QStringLiteral("keyId")).toString().toLatin1() != currentKeyId){
			isMadeWithCurrentKey = false;
		}
	}

	if (!isMadeWithCurrentKey || journalEntries.isEmpty()){
		// The new key was never kept: the rotation did not happen
		QFile::remove(journalPath);

		return;
	}

	if (!SaveEntries(filePath, journalEntries, errorMessage)){
		SendErrorMessage(0, QStringLiteral("The rotation of the master key cannot be finished: %1").arg(errorMessage), "CFileSecretStoreComp");

		return;
	}

	QFile::remove(journalPath);
	SendInfoMessage(0, QStringLiteral("An interrupted rotation of the master key was finished"), "CFileSecretStoreComp");
}


QString CFileSecretStoreComp::GetRotationJournalPath(const QString& filePath)
{
	return filePath + QStringLiteral(".rotating");
}


QByteArray CFileSecretStoreComp::GetDataKeyContext(const QByteArray& name)
{
	return QByteArrayLiteral("imtcore-secret/v1/key/") + name;
}


QByteArray CFileSecretStoreComp::GetValueContext(const QByteArray& name, int version)
{
	return QByteArrayLiteral("imtcore-secret/v1/value/") + name + '/' + QByteArray::number(version);
}


} // namespace imtcrypt


