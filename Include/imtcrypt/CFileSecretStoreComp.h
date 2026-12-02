// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <ifile/IFileNameParam.h>

// ImtCore includes
#include <imtcrypt/IKeyWrapper.h>
#include <imtcrypt/ISecretStore.h>
#include <imtcrypt/ISecretStoreMaintenance.h>


namespace imtcrypt
{


/**
	Secret store in one JSON file, with envelope encryption:
	- every secret has its own random data key and is encrypted with AES-256-GCM; the name and the version of the
	  secret are authenticated, so a value moved to another name does not decrypt;
	- the data key is wrapped by an IKeyWrapper (master key of the operating system, later TPM, HSM or Vault)
	  and stored with the ID of the master key.

	The file holds no secret in plain text and is written atomically, readable by the owner only. Several processes
	may share it: writes are serialized by a lock file. A file that cannot be read is never overwritten, and nothing
	is written while the master key is missing or another one than the stored entries were made with.

	\ingroup Cryptography
*/
class CFileSecretStoreComp:
			public ilog::CLoggerComponentBase,
			virtual public ISecretStore,
			virtual public ISecretStoreMaintenance
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CFileSecretStoreComp);
		I_REGISTER_INTERFACE(ISecretStore);
		I_REGISTER_INTERFACE(ISecretStoreMaintenance);
		I_ASSIGN(m_keyWrapperCompPtr, "KeyWrapper", "Encryption of the data keys", true, "KeyWrapper");
		I_ASSIGN(m_filePathAttrPtr, "FilePath", "Path of the store file; FileNameParam takes precedence", false, "");
		I_ASSIGN(m_fileNameParamCompPtr, "FileNameParam", "Path of the store file, a setting", false, "FileNameParam");
	I_END_COMPONENT;

	// reimplemented (ISecretStore)
	virtual ReadResult GetSecret(const QByteArray& name, QByteArray& secret) const override;
	virtual bool SetSecret(const QByteArray& name, const QByteArray& secret) override;
	virtual bool AddSecret(const QByteArray& name, const QByteArray& secret) override;
	virtual bool RemoveSecret(const QByteArray& name) override;
	virtual QByteArrayList GetSecretNames(bool* isReadPtr = nullptr) const override;

	// reimplemented (ISecretStoreMaintenance)
	virtual Status GetStatus() const override;
	virtual bool ExportRecovery(const QByteArray& passphrase, QByteArray& recoveryDocument, QString& errorMessage) const override;
	virtual bool ImportRecovery(const QByteArray& recoveryDocument, const QByteArray& passphrase, QString& errorMessage) override;
	virtual bool RotateMasterKey(QByteArray& newKeyId, QString& errorMessage) override;

	static bool IsValidName(const QByteArray& name);

protected:
	QString GetFilePath() const;

private:
	/**
		Read the entries of the file; a missing file is an empty store.
		\return False if the file exists but cannot be read or is not a store of a known version.
	*/
	bool LoadEntries(const QString& filePath, QJsonObject& entries, QString& errorMessage) const;
	bool SaveEntries(const QString& filePath, const QJsonObject& entries, QString& errorMessage) const;
	/// Store the secret under the lock of the file; with \a onlyIfMissing an existing one is kept and false returned
	bool WriteSecret(const QByteArray& name, const QByteArray& secret, bool onlyIfMissing);
	/// The master key may encrypt new entries: it exists (or is created for an empty store) and made all stored ones
	bool PrepareKeyForWrite(const QJsonObject& entries, QByteArray& keyId, QString& errorMessage);

	/**
		Finish a rotation that was interrupted after the new master key was kept but before the store was replaced:
		the journal \c <file>.rotating holds the store under the new key. Needs m_mutex.
	*/
	void FinishPendingRotation(const QString& filePath) const;
	static QString GetRotationJournalPath(const QString& filePath);

	static QByteArray GetDataKeyContext(const QByteArray& name);
	static QByteArray GetValueContext(const QByteArray& name, int version);

	I_REF(IKeyWrapper, m_keyWrapperCompPtr);
	I_ATTR(QString, m_filePathAttrPtr);
	I_REF(ifile::IFileNameParam, m_fileNameParamCompPtr);

	mutable QMutex m_mutex;
};


} // namespace imtcrypt


