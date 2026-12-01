// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CSecretKeyFileComp.h>


// Qt includes
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QSaveFile>

// OpenSSL includes
#include <openssl/rand.h>

// ImtCore includes
#include <imtcrypt/CAuthenticatedEncryption.h>


namespace imtcrypt
{


namespace
{


/// Milliseconds a server waits for another one creating the key file
const int s_keyFileLockTimeout = 10000;


QByteArray ReadKey(const QString& filePath, QString& errorMessage)
{
	const int keySize = CAuthenticatedEncryption::KEY_SIZE;

	QFile file(filePath);
	if (!file.open(QIODevice::ReadOnly)){
		errorMessage = QStringLiteral("Unable to read the key file '%1'").arg(filePath);
		return QByteArray();
	}

	const QByteArray key = file.read(keySize + 1);
	if (key.size() != keySize){
		// A damaged key must not be replaced: the secrets encrypted with it would be lost
		errorMessage = QStringLiteral("The key file '%1' is damaged (expected %2 bytes)").arg(filePath).arg(keySize);
		return QByteArray();
	}

	return key;
}


} // anonymous namespace


// public methods

CSecretKeyFileComp::CSecretKeyFileComp()
{
}


// reimplemented (ISecretKeyProvider)

QByteArray CSecretKeyFileComp::GetSecretKey() const
{
	const QString filePath = GetFilePath();
	if (filePath.isEmpty()){
		return QByteArray();
	}

	QMutexLocker locker(&m_mutex);

	if (!m_key.isEmpty() && m_keyFilePath == filePath){
		return m_key;
	}

	QString errorMessage;
	const QByteArray key = LoadOrCreateKey(filePath, errorMessage);
	if (key.isEmpty()){
		locker.unlock();
		SendErrorMessage(0, errorMessage, "CSecretKeyFileComp");

		return QByteArray();
	}

	m_key = key;
	m_keyFilePath = filePath;

	return m_key;
}


QByteArray CSecretKeyFileComp::LoadOrCreateKey(const QString& filePath, QString& errorMessage)
{
	const int keySize = CAuthenticatedEncryption::KEY_SIZE;

	if (QFile::exists(filePath)){
		return ReadKey(filePath, errorMessage);
	}

	if (!QDir().mkpath(QFileInfo(filePath).absolutePath())){
		errorMessage = QStringLiteral("Unable to create the folder of the key file '%1'").arg(filePath);
		return QByteArray();
	}

	// Servers starting together create one key only: the creation is locked, and the file is checked again under the lock
	QLockFile lockFile(filePath + QStringLiteral(".lock"));
	if (!lockFile.tryLock(s_keyFileLockTimeout)){
		errorMessage = QStringLiteral("The key file '%1' is locked by another process").arg(filePath);
		return QByteArray();
	}

	if (QFile::exists(filePath)){
		return ReadKey(filePath, errorMessage);
	}

	QByteArray key(keySize, Qt::Uninitialized);
	if (RAND_bytes(reinterpret_cast<unsigned char*>(key.data()), keySize) != 1){
		errorMessage = QStringLiteral("No random bytes for a new key");
		return QByteArray();
	}

	// Written to a temporary file first, so a failure never leaves a half written key
	QSaveFile saveFile(filePath);
	if (!saveFile.open(QIODevice::WriteOnly)){
		errorMessage = QStringLiteral("Unable to create the key file '%1'").arg(filePath);
		return QByteArray();
	}

	saveFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
	if (saveFile.write(key) != keySize || !saveFile.commit()){
		errorMessage = QStringLiteral("Unable to write the key file '%1'").arg(filePath);
		return QByteArray();
	}

	QFile::setPermissions(filePath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);

	return key;
}


// private methods

QString CSecretKeyFileComp::GetFilePath() const
{
	if (m_fileNameParamCompPtr.IsValid()){
		const QString path = m_fileNameParamCompPtr->GetPath();
		if (!path.isEmpty()){
			return path;
		}
	}

	return *m_filePathAttrPtr;
}


} // namespace imtcrypt


