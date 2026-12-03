// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtcrypt/IKeyWrapper.h>
#include <imtcrypt/IMasterKeySource.h>


namespace imtcrypt
{


/**
	Wraps data keys with AES-256-GCM under the master key of an IMasterKeySource.
	The master key is read once and kept in memory; a failed read is tried again on the next use.

	\ingroup Cryptography
*/
class CMasterKeyWrapperComp:
			public ilog::CLoggerComponentBase,
			virtual public IKeyWrapper
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CMasterKeyWrapperComp);
		I_REGISTER_INTERFACE(IKeyWrapper);
		I_ASSIGN(m_masterKeySourceCompPtr, "MasterKeySource", "Where the master key is kept", true, "MasterKeySource");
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

	/**
		Identifier of a master key: the first 8 bytes of HMAC-SHA256(key, "imtcore-key-id"), hex.
	*/
	static QByteArray CalculateKeyId(const QByteArray& masterKey);

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

private:
	/// Needs m_mutex
	KeyState EnsureKey(QString& errorMessage) const;
	static QByteArray GetWrapContext(const QByteArray& context);

	I_REF(IMasterKeySource, m_masterKeySourceCompPtr);

	mutable QMutex m_mutex;
	mutable QByteArray m_masterKey;
	mutable QByteArray m_keyId;
	/// New master key of a rotation, not yet kept by the source
	QByteArray m_pendingKey;
};


} // namespace imtcrypt


