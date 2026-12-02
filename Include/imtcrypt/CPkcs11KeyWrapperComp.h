// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QLibrary>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtcrypt/IKeyWrapper.h>


namespace imtcrypt
{


/**
	Master key in a hardware security module, smart card or TPM with a PKCS#11 module (Cryptoki 2.40 or later):
	an AES-256 key that is created in the token, marked sensitive and not extractable, and never leaves it.
	Data keys are wrapped by the token with AES-GCM; the context is the additional authenticated data.

	Works with any module that exports the C_* functions, e.g. SoftHSM, tpm2-pkcs11 (TPM on Linux), YubiHSM,
	OpenSC smart cards and network HSMs.

	- The PIN of the token user is read from PinFilePath (one line); "$CREDENTIALS_DIRECTORY" in the path is replaced,
	  so a systemd credential can hold it. The file is read for each new session and not kept.
	- Export and import of the key are not supported: back up the token with its own means.
	- Rotation creates a new key in the token; the old one is kept under the label "<KeyLabel>.retired.<ID>".

	\ingroup Cryptography
*/
class CPkcs11KeyWrapperComp:
			public ilog::CLoggerComponentBase,
			virtual public IKeyWrapper
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CPkcs11KeyWrapperComp);
		I_REGISTER_INTERFACE(IKeyWrapper);
		I_ASSIGN(m_modulePathAttrPtr, "ModulePath", "Path of the PKCS#11 module, e.g. /usr/lib/softhsm/libsofthsm2.so", true, "");
		I_ASSIGN(m_tokenLabelAttrPtr, "TokenLabel", "Label of the token that holds the key", true, "");
		I_ASSIGN(m_keyLabelAttrPtr, "KeyLabel", "Label of the AES key in the token", true, "imtcore-master-key");
		I_ASSIGN(m_pinFilePathAttrPtr, "PinFilePath", "File with the PIN of the token user; $CREDENTIALS_DIRECTORY is replaced", true, "");
	I_END_COMPONENT;

	CPkcs11KeyWrapperComp();

	// reimplemented (IKeyWrapper)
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
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

private:
	struct Functions;

	/// Loads the module, opens and logs in a session; needs m_mutex
	bool EnsureSession(QString& errorMessage) const;
	void CloseSession() const;
	/// The new key of a rotation stopped inside CommitPendingKey() becomes the current one; needs a session
	void FinishInterruptedCommit() const;
	/// Object handle of the key with \c label, 0 if there is none; needs a session
	unsigned long FindKey(const QByteArray& label, QString& errorMessage, bool* isFoundPtr) const;
	bool GenerateKey(const QByteArray& label, QString& errorMessage) const;
	QByteArray CalculateKeyId(unsigned long keyHandle) const;
	bool Encrypt(unsigned long keyHandle, const QByteArray& plain, const QByteArray& context, QByteArray& result) const;
	bool Decrypt(unsigned long keyHandle, const QByteArray& data, const QByteArray& context, QByteArray& plain) const;
	bool SetLabel(unsigned long keyHandle, const QByteArray& label) const;
	QByteArray ReadPin(QString& errorMessage) const;
	QByteArray GetPendingLabel() const;

	I_ATTR(QString, m_modulePathAttrPtr);
	I_ATTR(QString, m_tokenLabelAttrPtr);
	I_ATTR(QByteArray, m_keyLabelAttrPtr);
	I_ATTR(QString, m_pinFilePathAttrPtr);

	mutable QMutex m_mutex;
	mutable QLibrary m_library;
	mutable Functions* m_functionsPtr;
	mutable bool m_isInitialized;
	mutable unsigned long m_session;
	mutable bool m_isSessionOpen;
	mutable QByteArray m_tokenSerial;
};


} // namespace imtcrypt


