// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtcrypt/IKeyWrapper.h>


namespace imtcrypt
{


/**
	Master key in the TPM of a Windows machine (Microsoft Platform Crypto Provider): an RSA-2048 key that the TPM
	creates and never releases. Data keys are wrapped with RSA-OAEP together with a hash of the context, which is
	checked when unwrapping.

	Windows only; on other systems the key is reported as not available. On Linux use a TPM-bound systemd credential
	(PlatformMasterKeySource) or tpm2-pkcs11 with CPkcs11KeyWrapperComp.

	- Export and import are not possible: a TPM key is lost with the machine. Use it for machines whose secrets can be
	  set again (or back the secrets up elsewhere).
	- Rotation is not supported by this wrapper.

	\ingroup Cryptography
*/
class CTpmKeyWrapperComp:
			public ilog::CLoggerComponentBase,
			virtual public IKeyWrapper
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTpmKeyWrapperComp);
		I_REGISTER_INTERFACE(IKeyWrapper);
		I_ASSIGN(m_keyNameAttrPtr, "KeyName", "Name of the TPM key", true, "ImtCore master key");
		I_ASSIGN(m_isMachineKeyAttrPtr, "MachineKey", "Key of the machine (any account of it) instead of the account of the process", true, false);
	I_END_COMPONENT;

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

	/// The data wrapped by the TPM: 16 bytes of SHA-256 of the context, then the key
	static QByteArray CreateBoundKey(const QByteArray& key, const QByteArray& context);
	/// The key of CreateBoundKey() if the context fits
	static bool OpenBoundKey(const QByteArray& boundKey, const QByteArray& context, QByteArray& key);

private:
	I_ATTR(QString, m_keyNameAttrPtr);
	I_ATTR(bool, m_isMachineKeyAttrPtr);

	mutable QMutex m_mutex;
};


} // namespace imtcrypt


