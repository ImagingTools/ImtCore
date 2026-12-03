// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CMfaCredential.h>


// ACF includes
#include <istd/CChangeNotifier.h>
#include <iser/CArchiveTag.h>
#include <iser/CPrimitiveTypesSerializer.h>


namespace imtauth
{


namespace
{


template <typename Value>
void AssignValue(istd::IChangeable& object, Value& member, const Value& value)
{
	if (member != value){
		istd::CChangeNotifier notifier(&object);
		member = value;
	}
}


} // anonymous namespace


CMfaCredential::CMfaCredential()
	:m_lastUsedStep(-1),
	m_revision(0)
{
}


// reimplemented (imtauth::IMfaCredential)

QByteArray CMfaCredential::GetUserId() const
{
	return m_userId;
}


void CMfaCredential::SetUserId(const QByteArray& userId)
{
	AssignValue(*this, m_userId, userId);
}


QByteArray CMfaCredential::GetEncryptedSecret() const
{
	return m_encryptedSecret;
}


void CMfaCredential::SetEncryptedSecret(const QByteArray& encryptedSecret)
{
	AssignValue(*this, m_encryptedSecret, encryptedSecret);
}


QDateTime CMfaCredential::GetEnrolledAt() const
{
	return m_enrolledAt;
}


void CMfaCredential::SetEnrolledAt(const QDateTime& enrolledAt)
{
	AssignValue(*this, m_enrolledAt, enrolledAt);
}


qint64 CMfaCredential::GetLastUsedStep() const
{
	return m_lastUsedStep;
}


void CMfaCredential::SetLastUsedStep(qint64 step)
{
	AssignValue(*this, m_lastUsedStep, step);
}


QByteArrayList CMfaCredential::GetRecoveryCodeHashes() const
{
	return m_recoveryCodeHashes;
}


void CMfaCredential::SetRecoveryCodeHashes(const QByteArrayList& hashes)
{
	AssignValue(*this, m_recoveryCodeHashes, hashes);
}


qint64 CMfaCredential::GetRevision() const
{
	return m_revision;
}


void CMfaCredential::SetRevision(qint64 revision)
{
	AssignValue(*this, m_revision, revision);
}


// reimplemented (iser::ISerializable)

bool CMfaCredential::Serialize(iser::IArchive& archive)
{
	istd::CChangeNotifier notifier(archive.IsStoring() ? nullptr : this);

	bool retVal = true;

	iser::CArchiveTag userIdTag("UserId", "Object ID of the user", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(userIdTag);
	retVal = retVal && archive.Process(m_userId);
	retVal = retVal && archive.EndTag(userIdTag);

	// Base64, so every archive keeps the bytes
	QByteArray encryptedSecretText = m_encryptedSecret.toBase64();
	iser::CArchiveTag secretTag("EncryptedSecret", "Encrypted secret of the one-time passwords", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(secretTag);
	retVal = retVal && archive.Process(encryptedSecretText);
	retVal = retVal && archive.EndTag(secretTag);
	if (!archive.IsStoring()){
		m_encryptedSecret = QByteArray::fromBase64(encryptedSecretText);
	}

	iser::CArchiveTag enrolledAtTag("EnrolledAt", "Time of the enrollment", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(enrolledAtTag);
	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeDateTime(archive, m_enrolledAt);
	retVal = retVal && archive.EndTag(enrolledAtTag);

	QByteArray lastUsedStepText = QByteArray::number(m_lastUsedStep);
	iser::CArchiveTag lastUsedStepTag("LastUsedStep", "Time step of the last accepted code", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(lastUsedStepTag);
	retVal = retVal && archive.Process(lastUsedStepText);
	retVal = retVal && archive.EndTag(lastUsedStepTag);
	if (!archive.IsStoring()){
		bool isNumber = false;
		const qint64 step = lastUsedStepText.toLongLong(&isNumber);
		m_lastUsedStep = isNumber ? step : -1;
	}

	retVal = retVal && iser::CPrimitiveTypesSerializer::SerializeContainer<QByteArrayList>(archive, m_recoveryCodeHashes, "RecoveryCodeHashes", "Hash");

	QByteArray revisionText = QByteArray::number(m_revision);
	iser::CArchiveTag revisionTag("Revision", "Revision of the stored state", iser::CArchiveTag::TT_LEAF);
	retVal = retVal && archive.BeginTag(revisionTag);
	retVal = retVal && archive.Process(revisionText);
	retVal = retVal && archive.EndTag(revisionTag);
	if (!archive.IsStoring()){
		bool isNumber = false;
		const qint64 revision = revisionText.toLongLong(&isNumber);
		retVal = retVal && isNumber;
		m_revision = isNumber ? revision : 0;
	}

	return retVal;
}


// reimplemented (istd::IChangeable)

bool CMfaCredential::CopyFrom(const IChangeable& object, CompatibilityMode /*mode*/)
{
	const IMfaCredential* sourcePtr = dynamic_cast<const IMfaCredential*>(&object);
	if (sourcePtr == nullptr){
		return false;
	}

	istd::CChangeNotifier notifier(this);

	m_userId = sourcePtr->GetUserId();
	m_encryptedSecret = sourcePtr->GetEncryptedSecret();
	m_enrolledAt = sourcePtr->GetEnrolledAt();
	m_lastUsedStep = sourcePtr->GetLastUsedStep();
	m_recoveryCodeHashes = sourcePtr->GetRecoveryCodeHashes();
	m_revision = sourcePtr->GetRevision();

	return true;
}


bool CMfaCredential::IsEqual(const IChangeable& object) const
{
	const IMfaCredential* otherPtr = dynamic_cast<const IMfaCredential*>(&object);
	if (otherPtr == nullptr){
		return false;
	}

	return m_userId == otherPtr->GetUserId()
				&& m_encryptedSecret == otherPtr->GetEncryptedSecret()
				&& m_enrolledAt == otherPtr->GetEnrolledAt()
				&& m_lastUsedStep == otherPtr->GetLastUsedStep()
				&& m_recoveryCodeHashes == otherPtr->GetRecoveryCodeHashes()
				&& m_revision == otherPtr->GetRevision();
}


istd::IChangeableUniquePtr CMfaCredential::CloneMe(CompatibilityMode mode) const
{
	istd::IChangeableUniquePtr clonePtr(new CMfaCredential);
	if (clonePtr->CopyFrom(*this, mode)){
		return clonePtr;
	}

	return nullptr;
}


bool CMfaCredential::ResetData(CompatibilityMode /*mode*/)
{
	istd::CChangeNotifier notifier(this);

	m_userId.clear();
	m_encryptedSecret.clear();
	m_enrolledAt = QDateTime();
	m_lastUsedStep = -1;
	m_recoveryCodeHashes.clear();
	m_revision = 0;

	return true;
}


} // namespace imtauth


