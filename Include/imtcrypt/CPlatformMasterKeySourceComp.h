// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <ifile/IFileNameParam.h>

// ImtCore includes
#include <imtcrypt/IMasterKeySource.h>


namespace imtcrypt
{


/**
	Master key protected by the operating system the application runs on:
	- Windows: a key file encrypted with the data protection API (DPAPI), readable only by the account of the
	  process (or by any account of the machine, see MachineScope).
	- macOS (and iOS): a generic password item in the Keychain, service KeychainService, account KeyName.
	- Linux: the systemd credential KeyName, decrypted by systemd for the service ($CREDENTIALS_DIRECTORY;
	  TPM2-bound if the machine has a TPM). It is created by the administrator with systemd-creds, never by the
	  application. Without it the key is kept in a key file readable by the owner only, unless AllowPlainKeyFile is off.

	\ingroup Cryptography
*/
class CPlatformMasterKeySourceComp:
			public ilog::CLoggerComponentBase,
			virtual public IMasterKeySource
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CPlatformMasterKeySourceComp);
		I_REGISTER_INTERFACE(IMasterKeySource);
		I_ASSIGN(m_keyNameAttrPtr, "KeyName", "Name of the key: Keychain account on macOS, credential name on Linux", true, "imtcore-master-key");
		I_ASSIGN(m_keychainServiceAttrPtr, "KeychainService", "Service of the Keychain item on macOS", true, "ImtCore");
		I_ASSIGN(m_keyFilePathAttrPtr, "KeyFilePath", "Key file on Windows (DPAPI) and the fallback on Linux; KeyFileParam takes precedence", false, "");
		I_ASSIGN(m_keyFileParamCompPtr, "KeyFileParam", "Key file on Windows (DPAPI) and the fallback on Linux, a setting", false, "KeyFileParam");
		I_ASSIGN(m_isMachineScopeAttrPtr, "MachineScope", "Windows: any account of the machine may read the key, not only the one of the process", true, false);
		I_ASSIGN(m_allowPlainKeyFileAttrPtr, "AllowPlainKeyFile", "Linux: without the systemd credential use a key file readable by the owner only", true, true);
	I_END_COMPONENT;

	// reimplemented (IMasterKeySource)
	virtual KeyState LoadMasterKey(QByteArray& key, QString& errorMessage) const override;
	virtual bool CreateMasterKey(QByteArray& key, QString& errorMessage) override;
	virtual bool StoreMasterKey(const QByteArray& key, QString& errorMessage) override;
	virtual bool ReplaceMasterKey(const QByteArray& key, QString& errorMessage) override;
	virtual QString GetProtectionName() const override;

	/**
		Key of exactly KEY_SIZE bytes in a file, protected by the operating system if \c isProtected (DPAPI on
		Windows; elsewhere the file must not be protected). Missing file: KS_MISSING.
	*/
	static KeyState LoadKeyFile(const QString& filePath, bool isProtected, QByteArray& key, QString& errorMessage);
	/**
		Write a new key file, readable and writable by the owner only. Refuses an existing file.
	*/
	static bool CreateKeyFile(const QString& filePath, bool isProtected, bool isMachineScope, QByteArray& key, QString& errorMessage);
	/**
		Write \c key to a key file atomically, readable and writable by the owner only.
		\param isReplacing	False: refuse an existing file. True: refuse a missing file and replace an existing one.
	*/
	static bool WriteKeyFile(const QString& filePath, const QByteArray& key, bool isProtected, bool isMachineScope, bool isReplacing, QString& errorMessage);
	/**
		Key from the systemd credential \c name in \c credentialsDirectory.
		KS_MISSING if the directory is empty or holds no such credential.
	*/
	static KeyState LoadSystemdCredential(const QString& credentialsDirectory, const QString& name, QByteArray& key, QString& errorMessage);

protected:
	QString GetKeyFilePath() const;
	/// Key file on Linux without the systemd credential; empty with an error if that is not allowed
	QString GetLinuxKeyFilePath(QString& errorMessage) const;
	/// Value of $CREDENTIALS_DIRECTORY; tests replace it
	virtual QString GetCredentialsDirectory() const;

private:
	I_ATTR(QByteArray, m_keyNameAttrPtr);
	I_ATTR(QString, m_keychainServiceAttrPtr);
	I_ATTR(QString, m_keyFilePathAttrPtr);
	I_REF(ifile::IFileNameParam, m_keyFileParamCompPtr);
	I_ATTR(bool, m_isMachineScopeAttrPtr);
	I_ATTR(bool, m_allowPlainKeyFileAttrPtr);
};


} // namespace imtcrypt


