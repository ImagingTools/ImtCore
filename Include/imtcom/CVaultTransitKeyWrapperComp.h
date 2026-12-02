// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtcrypt/IKeyWrapper.h>


namespace imtcom
{


/**
	Master key in HashiCorp Vault or OpenBao, transit secrets engine: the key stays in Vault, which encrypts and
	decrypts the data keys. The key is created as a derived aes256-gcm96 key, and the context of each data key is
	the derivation context, so a wrapped key moved to another secret does not decrypt.

	- Authentication: a token from TokenFilePath, or AppRole (RoleIdFilePath, SecretIdFilePath) with a new login
	  when Vault refuses the token. "$CREDENTIALS_DIRECTORY" in the paths is replaced (systemd credentials).
	- TLS is always verified; CaCertificatePath adds the certificate authority of the Vault server.
	- Rotation rotates the key in Vault; Vault keeps the old versions, so nothing becomes unreadable. The key ID does
	  not change with a rotation.
	- Export and import are not supported: Vault keeps and backs up the key.

	\ingroup Cryptography
*/
class CVaultTransitKeyWrapperComp:
			public ilog::CLoggerComponentBase,
			virtual public imtcrypt::IKeyWrapper
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CVaultTransitKeyWrapperComp);
		I_REGISTER_INTERFACE(imtcrypt::IKeyWrapper);
		I_ASSIGN(m_addressAttrPtr, "Address", "Address of the Vault server, e.g. https://vault.example:8200", true, "");
		I_ASSIGN(m_namespaceAttrPtr, "Namespace", "Vault namespace (Enterprise, OpenBao); empty for none", true, "");
		I_ASSIGN(m_mountAttrPtr, "Mount", "Path of the transit secrets engine", true, "transit");
		I_ASSIGN(m_keyNameAttrPtr, "KeyName", "Name of the transit key", true, "imtcore-master-key");
		I_ASSIGN(m_tokenFilePathAttrPtr, "TokenFilePath", "File with a Vault token; used if no AppRole is configured", true, "");
		I_ASSIGN(m_authMountAttrPtr, "AppRoleMount", "Path of the AppRole auth method", true, "approle");
		I_ASSIGN(m_roleIdFilePathAttrPtr, "RoleIdFilePath", "File with the AppRole role ID", true, "");
		I_ASSIGN(m_secretIdFilePathAttrPtr, "SecretIdFilePath", "File with the AppRole secret ID", true, "");
		I_ASSIGN(m_caCertificatePathAttrPtr, "CaCertificatePath", "PEM file of the certificate authority of the Vault server; empty: the system ones", true, "");
		I_ASSIGN(m_timeoutAttrPtr, "Timeout", "Timeout of one request in milliseconds", true, 10000);
	I_END_COMPONENT;

	CVaultTransitKeyWrapperComp();

	// reimplemented (imtcrypt::IKeyWrapper)
	virtual KeyState GetKeyState(QString* errorMessagePtr = nullptr) const override;
	virtual bool CreateKey(QString& errorMessage) override;
	virtual QByteArray GetKeyId() const override;
	virtual bool WrapKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const override;
	virtual bool UnwrapKey(const QByteArray& wrappedKey, const QByteArray& context, QByteArray& key) const override;
	virtual QString GetProtectionName() const override;
	virtual bool ExportKey(QByteArray& key, QString& errorMessage) const override;
	virtual bool ImportKey(const QByteArray& key, QString& errorMessage) override;
	virtual bool CreatePendingKey(QByteArray& pendingKeyId, QString& errorMessage) override;
	virtual bool WrapKeyWithPendingKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const override;
	virtual bool CommitPendingKey(QString& errorMessage) override;
	virtual void DiscardPendingKey() override;

protected:
	struct Response
	{
		/// HTTP status; 0 if there was no answer
		int status = 0;
		QJsonObject body;
		QString error;
	};

	/**
		One request to Vault; tests replace it. Runs in a network thread of its own: the calling thread waits and runs
		none of its events meanwhile.
	*/
	virtual Response SendRequest(const QByteArray& method, const QString& path, const QJsonObject& body, const QByteArray& token) const;

private:
	/// The request itself; called in the network thread
	Response ExecuteRequest(const QByteArray& method, const QString& path, const QJsonObject& body, const QByteArray& token) const;
	/// Request with the token, a new login and one retry if Vault refuses the token itself; needs m_mutex
	Response Send(const QByteArray& method, const QString& path, const QJsonObject& body = QJsonObject()) const;
	/// False if Vault refuses the token; a 403 for an accepted token is a right its policy lacks
	bool IsTokenAccepted() const;
	bool Login(QString& errorMessage) const;
	QByteArray ReadFile(const QString& path) const;
	QString GetKeyPath(const QString& operation) const;
	static QString GetErrorText(const Response& response);

	I_ATTR(QString, m_addressAttrPtr);
	I_ATTR(QString, m_namespaceAttrPtr);
	I_ATTR(QString, m_mountAttrPtr);
	I_ATTR(QString, m_keyNameAttrPtr);
	I_ATTR(QString, m_tokenFilePathAttrPtr);
	I_ATTR(QString, m_authMountAttrPtr);
	I_ATTR(QString, m_roleIdFilePathAttrPtr);
	I_ATTR(QString, m_secretIdFilePathAttrPtr);
	I_ATTR(QString, m_caCertificatePathAttrPtr);
	I_ATTR(int, m_timeoutAttrPtr);

	mutable QMutex m_mutex;
	mutable QByteArray m_token;
	/// The key was found as a derived key; checked again after any refused request
	mutable bool m_isKeyChecked;
};


} // namespace imtcom


