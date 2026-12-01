// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CMasterKeyWrapperComp.h>


// Qt includes
#include <QtCore/QMessageAuthenticationCode>

// OpenSSL includes
#include <openssl/crypto.h>

// ImtCore includes
#include <imtcrypt/CAuthenticatedEncryption.h>


namespace imtcrypt
{


// reimplemented (IKeyWrapper)

IKeyWrapper::KeyState CMasterKeyWrapperComp::GetKeyState(QString* errorMessagePtr) const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	const KeyState retVal = EnsureKey(errorMessage);
	if (errorMessagePtr != nullptr){
		*errorMessagePtr = errorMessage;
	}

	return retVal;
}


bool CMasterKeyWrapperComp::CreateKey(QString& errorMessage)
{
	QMutexLocker locker(&m_mutex);

	if (!m_masterKey.isEmpty()){
		errorMessage = QStringLiteral("A master key exists already");

		return false;
	}

	QByteArray key;
	if (!m_masterKeySourceCompPtr->CreateMasterKey(key, errorMessage)){
		return false;
	}

	if (key.size() != IMasterKeySource::KEY_SIZE){
		OPENSSL_cleanse(key.data(), size_t(key.size()));
		errorMessage = QStringLiteral("The new master key has a wrong size");

		return false;
	}

	m_masterKey = key;
	m_keyId = CalculateKeyId(m_masterKey);
	OPENSSL_cleanse(key.data(), size_t(key.size()));
	const QByteArray keyId = m_keyId;

	locker.unlock();
	SendInfoMessage(0, QStringLiteral("A new master key %1 was created (%2)").arg(QString::fromLatin1(keyId), m_masterKeySourceCompPtr->GetProtectionName()), "CMasterKeyWrapperComp");

	return true;
}


QByteArray CMasterKeyWrapperComp::GetKeyId() const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	if (EnsureKey(errorMessage) != KS_AVAILABLE){
		return QByteArray();
	}

	return m_keyId;
}


bool CMasterKeyWrapperComp::WrapKey(const QByteArray& key, const QByteArray& context, QByteArray& wrappedKey) const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	if (EnsureKey(errorMessage) != KS_AVAILABLE){
		return false;
	}

	wrappedKey = CAuthenticatedEncryption::Encrypt(m_masterKey, key, GetWrapContext(context));

	return !wrappedKey.isEmpty();
}


bool CMasterKeyWrapperComp::UnwrapKey(const QByteArray& wrappedKey, const QByteArray& context, QByteArray& key) const
{
	QMutexLocker locker(&m_mutex);

	QString errorMessage;
	if (EnsureKey(errorMessage) != KS_AVAILABLE){
		return false;
	}

	return CAuthenticatedEncryption::Decrypt(m_masterKey, wrappedKey, GetWrapContext(context), key);
}


// public static methods

QByteArray CMasterKeyWrapperComp::CalculateKeyId(const QByteArray& masterKey)
{
	const QByteArray hash = QMessageAuthenticationCode::hash(QByteArrayLiteral("imtcore-key-id"), masterKey, QCryptographicHash::Sha256);

	return hash.left(8).toHex();
}


// protected methods

// reimplemented (icomp::CComponentBase)

void CMasterKeyWrapperComp::OnComponentDestroyed()
{
	{
		QMutexLocker locker(&m_mutex);
		if (!m_masterKey.isEmpty()){
			OPENSSL_cleanse(m_masterKey.data(), size_t(m_masterKey.size()));
		}
		m_masterKey.clear();
		m_keyId.clear();
	}

	BaseClass::OnComponentDestroyed();
}


// private methods

IKeyWrapper::KeyState CMasterKeyWrapperComp::EnsureKey(QString& errorMessage) const
{
	if (!m_masterKey.isEmpty()){
		return KS_AVAILABLE;
	}

	QByteArray key;
	const IMasterKeySource::KeyState state = m_masterKeySourceCompPtr->LoadMasterKey(key, errorMessage);
	switch (state){
	case IMasterKeySource::KS_AVAILABLE:
		if (key.size() != IMasterKeySource::KEY_SIZE){
			OPENSSL_cleanse(key.data(), size_t(key.size()));
			errorMessage = QStringLiteral("The master key has a wrong size");

			return KS_FAILED;
		}

		m_masterKey = key;
		m_keyId = CalculateKeyId(m_masterKey);
		OPENSSL_cleanse(key.data(), size_t(key.size()));

		return KS_AVAILABLE;

	case IMasterKeySource::KS_MISSING:
		return KS_MISSING;

	default:
		return KS_FAILED;
	}
}


QByteArray CMasterKeyWrapperComp::GetWrapContext(const QByteArray& context)
{
	return QByteArrayLiteral("imtcore-wrap/v1/") + context;
}


} // namespace imtcrypt


