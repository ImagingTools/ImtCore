// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtcrypt/CSecretParamComp.h>


// OpenSSL includes
#include <openssl/crypto.h>
#include <openssl/rand.h>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <iprm/CTextParam.h>
#include <iser/CArchiveTag.h>
#include <iser/IArchive.h>


namespace imtcrypt
{


namespace
{


void Wipe(QString& text)
{
	if (!text.isEmpty()){
		OPENSSL_cleanse(text.data(), size_t(text.size()) * sizeof(QChar));
	}

	text.clear();
}


} // namespace


// reimplemented (iprm::ITextParam)

QByteArray CSecretParamComp::GetSecretName() const
{
	return *m_secretNameAttrPtr;
}


QString CSecretParamComp::GetText() const
{
	QMutexLocker locker(&m_mutex);

	if (!m_secretStoreCompPtr.IsValid()){
		if (m_plainValue.isEmpty() && *m_generatedLengthAttrPtr > 0){
			QByteArray randomBytes(*m_generatedLengthAttrPtr, Qt::Uninitialized);
			if (RAND_bytes(reinterpret_cast<unsigned char*>(randomBytes.data()), randomBytes.size()) == 1){
				m_plainValue = QString::fromLatin1(randomBytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
			}

			OPENSSL_cleanse(randomBytes.data(), size_t(randomBytes.size()));
		}

		return m_plainValue;
	}

	UpdateCache();

	return m_cachedValue;
}


void CSecretParamComp::SetText(const QString& text)
{
	StoreValue(text);
}


bool CSecretParamComp::IsReadOnly() const
{
	return false;
}


// reimplemented (iprm::INameParam)

const QString& CSecretParamComp::GetName() const
{
	// The interface wants a reference; one per thread, so another thread never changes it while it is copied
	static thread_local QString s_value;
	s_value = GetText();

	return s_value;
}


void CSecretParamComp::SetName(const QString& name)
{
	StoreValue(name);
}


bool CSecretParamComp::IsNameFixed() const
{
	return false;
}


// reimplemented (iser::ISerializable)

bool CSecretParamComp::Serialize(iser::IArchive& archive)
{
	const QByteArray tagId = *m_archiveTagIdAttrPtr;
	iser::CArchiveTag tag(tagId, tagId, iser::CArchiveTag::TT_LEAF);

	if (!m_secretStoreCompPtr.IsValid()){
		// An ordinary parameter; a generated key is created before it is written, so it is kept
		QString value = archive.IsStoring() ? GetText() : QString();
		istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);
		bool retVal = archive.BeginTag(tag);
		retVal = retVal && archive.Process(value);
		retVal = retVal && archive.EndTag(tag);
		if (retVal && !archive.IsStoring()){
			QMutexLocker locker(&m_mutex);
			m_plainValue = value;
		}

		return retVal;
	}

	// The secret is never written: the replaced parameter is kept as an empty text
	QString value;
	bool retVal = archive.BeginTag(tag);
	retVal = retVal && archive.Process(value);
	retVal = retVal && archive.EndTag(tag);

	if (retVal && !archive.IsStoring() && !value.isEmpty()){
		if (*m_migrateLegacyValueAttrPtr){
			if (StoreValue(value)){
				SendInfoMessage(0, QStringLiteral("The secret '%1' was moved from the settings to the secret store").arg(QString::fromUtf8(*m_secretNameAttrPtr)), "CSecretParamComp");
			}
		}
		else{
			SendWarningMessage(0, QStringLiteral("A value of '%1' in the settings is ignored; the secret store keeps it").arg(QString::fromUtf8(*m_secretNameAttrPtr)), "CSecretParamComp");
		}
	}

	Wipe(value);

	return retVal;
}


// reimplemented (istd::IChangeable)

int CSecretParamComp::GetSupportedOperations() const
{
	return SO_COPY | SO_CLONE | SO_COMPARE;
}


istd::IChangeableUniquePtr CSecretParamComp::CloneMe(CompatibilityMode /*mode*/) const
{
	iprm::CTextParam* clonePtr = new iprm::CTextParam;
	clonePtr->SetText(GetText());

	return istd::IChangeableUniquePtr(clonePtr);
}


bool CSecretParamComp::IsEqual(const istd::IChangeable& object) const
{
	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(&object);
	if (textParamPtr != nullptr){
		return textParamPtr->GetText() == GetText();
	}

	const iprm::INameParam* nameParamPtr = dynamic_cast<const iprm::INameParam*>(&object);
	if (nameParamPtr != nullptr){
		return nameParamPtr->GetName() == GetText();
	}

	return false;
}


bool CSecretParamComp::CopyFrom(const istd::IChangeable& object, CompatibilityMode /*mode*/)
{
	const iprm::ITextParam* textParamPtr = dynamic_cast<const iprm::ITextParam*>(&object);
	if (textParamPtr != nullptr){
		return textParamPtr->GetText() == GetText() || StoreValue(textParamPtr->GetText());
	}

	const iprm::INameParam* nameParamPtr = dynamic_cast<const iprm::INameParam*>(&object);
	if (nameParamPtr != nullptr){
		return nameParamPtr->GetName() == GetText() || StoreValue(nameParamPtr->GetName());
	}

	return false;
}


// protected methods

QDateTime CSecretParamComp::GetCurrentDateTime() const
{
	return QDateTime::currentDateTimeUtc();
}


// reimplemented (icomp::CComponentBase)

void CSecretParamComp::OnComponentDestroyed()
{
	{
		QMutexLocker locker(&m_mutex);
		Wipe(m_cachedValue);
		Wipe(m_plainValue);
		m_isCached = false;
	}

	BaseClass::OnComponentDestroyed();
}


// private methods

void CSecretParamComp::UpdateCache() const
{
	const QDateTime now = GetCurrentDateTime();
	if (m_isCached && m_cacheTime.secsTo(now) >= 0 && m_cacheTime.secsTo(now) < *m_cacheSecondsAttrPtr){
		return;
	}

	QByteArray secret;
	const ISecretStore::ReadResult result = m_secretStoreCompPtr->GetSecret(*m_secretNameAttrPtr, secret);
	switch (result){
	case ISecretStore::RR_FOUND:
		Wipe(m_cachedValue);
		m_cachedValue = QString::fromUtf8(secret);
		m_cacheTime = now;
		m_isCached = true;
		break;

	case ISecretStore::RR_NOT_FOUND:
		Wipe(m_cachedValue);
		m_isCached = false;

		if (*m_generatedLengthAttrPtr > 0){
			QByteArray randomBytes(*m_generatedLengthAttrPtr, Qt::Uninitialized);
			if (RAND_bytes(reinterpret_cast<unsigned char*>(randomBytes.data()), randomBytes.size()) == 1){
				const QByteArray generated = randomBytes.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
				// Another process may have created it meanwhile: the store decides, the value is read back
				if (m_secretStoreCompPtr->SetSecret(*m_secretNameAttrPtr, generated) &&
							m_secretStoreCompPtr->GetSecret(*m_secretNameAttrPtr, secret) == ISecretStore::RR_FOUND){
					m_cachedValue = QString::fromUtf8(secret);
					m_cacheTime = now;
					m_isCached = true;
				}
			}

			OPENSSL_cleanse(randomBytes.data(), size_t(randomBytes.size()));
		}
		break;

	default:
		// The last value read stays, and the store is asked again after CacheSeconds, not on every use.
		// Without a value read before the result is empty, never a default
		if (m_isCached){
			m_cacheTime = now;
		}
		else{
			Wipe(m_cachedValue);
		}
		break;
	}

	if (!secret.isEmpty()){
		OPENSSL_cleanse(secret.data(), size_t(secret.size()));
	}
}


bool CSecretParamComp::StoreValue(const QString& value)
{
	istd::CChangeNotifier notifier(this);

	if (!m_secretStoreCompPtr.IsValid()){
		QMutexLocker locker(&m_mutex);
		m_plainValue = value;

		return true;
	}

	const bool isStored = value.isEmpty() ?
				m_secretStoreCompPtr->RemoveSecret(*m_secretNameAttrPtr) :
				m_secretStoreCompPtr->SetSecret(*m_secretNameAttrPtr, value.toUtf8());

	QMutexLocker locker(&m_mutex);
	Wipe(m_cachedValue);
	m_isCached = false;

	if (!isStored){
		notifier.Abort();
	}

	return isStored;
}


} // namespace imtcrypt


