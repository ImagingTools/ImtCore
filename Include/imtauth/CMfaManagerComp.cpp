// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CMfaManagerComp.h>


// Qt includes
#include <QtCore/QDateTime>

// ACF includes
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtcrypt/CAuthenticatedEncryption.h>
#include <imtcrypt/CRecoveryCodes.h>
#include <imtcrypt/CTotp.h>


namespace imtauth
{


// public methods

CMfaManagerComp::CMfaManagerComp()
{
}


// reimplemented (IMfaManager)

IMfaManager::Status CMfaManagerComp::GetStatus(const QByteArray& userObjectId, const IUserInfo& userInfo) const
{
	Status retVal;
	retVal.isRequired = IsRequired(userInfo);

	istd::TUniqueInterfacePtr<IMfaCredential> credentialPtr = LoadCredential(userObjectId, &retVal.isRead);
	if (credentialPtr.IsValid()){
		retVal.isEnrolled = true;
		retVal.enrolledAt = credentialPtr->GetEnrolledAt();
		retVal.recoveryCodesLeft = int(credentialPtr->GetRecoveryCodeHashes().size());
	}

	return retVal;
}


bool CMfaManagerComp::IsEnrolled(const QByteArray& userObjectId, bool* isReadPtr) const
{
	return LoadCredential(userObjectId, isReadPtr).IsValid();
}


bool CMfaManagerComp::IsRequired(const IUserInfo& userInfo) const
{
	const bool isRequiredForAll = m_requiredForAllParamCompPtr.IsValid() ? m_requiredForAllParamCompPtr->IsEnabled() : *m_requiredForAllAttrPtr;
	if (isRequiredForAll){
		return true;
	}

	const bool isRequiredForAdministrators = m_requiredForAdministratorsParamCompPtr.IsValid()
				? m_requiredForAdministratorsParamCompPtr->IsEnabled()
				: *m_requiredForAdministratorsAttrPtr;

	return isRequiredForAdministrators && (userInfo.IsAdmin() || userInfo.GetId() == *m_superuserIdAttrPtr);
}


bool CMfaManagerComp::BeginEnrollment(
			const QByteArray& userObjectId,
			const QString& accountName,
			QByteArray& secretBase32,
			QString& otpAuthUri,
			QString& errorMessage)
{
	if (userObjectId.isEmpty()){
		errorMessage = QStringLiteral("Unknown user");
		return false;
	}

	if (m_secretKeyProviderCompPtr->GetSecretKey().isEmpty()){
		errorMessage = QStringLiteral("The key of the server is not available");
		return false;
	}

	bool isRead = true;
	const bool isEnrolled = IsEnrolled(userObjectId, &isRead);
	if (!isRead){
		errorMessage = QStringLiteral("The second factors cannot be read at the moment");
		return false;
	}

	if (isEnrolled){
		// A second app needs the removal of the first enrollment, so an attacker with the password alone cannot add his own
		errorMessage = QStringLiteral("A second factor is already set up for this user");
		return false;
	}

	const QByteArray secret = imtcrypt::CTotp::GenerateSecret();
	if (secret.isEmpty()){
		errorMessage = QStringLiteral("No random secret could be created");
		return false;
	}

	PendingEnrollment pendingEnrollment;
	pendingEnrollment.secret = secret;
	pendingEnrollment.expiresAt = GetCurrentTime() + ENROLLMENT_TIMEOUT;

	{
		QMutexLocker locker(&m_mutex);
		m_pendingEnrollments.insert(userObjectId, pendingEnrollment);
	}

	secretBase32 = imtcrypt::CTotp::EncodeBase32(secret);
	otpAuthUri = imtcrypt::CTotp::CreateOtpAuthUri(*m_issuerAttrPtr, accountName, secret);

	return true;
}


bool CMfaManagerComp::CompleteEnrollment(
			const QByteArray& userObjectId,
			const QByteArray& code,
			QByteArrayList& recoveryCodes,
			QString& errorMessage)
{
	QMutexLocker locker(&m_mutex);

	const qint64 now = GetCurrentTime();
	const PendingEnrollment pendingEnrollment = m_pendingEnrollments.value(userObjectId);
	if (pendingEnrollment.secret.isEmpty() || pendingEnrollment.expiresAt < now){
		m_pendingEnrollments.remove(userObjectId);
		errorMessage = QStringLiteral("No enrollment is waiting for a confirmation; start it again");
		return false;
	}

	qint64 matchedStep = -1;
	if (!imtcrypt::CTotp::VerifyCode(pendingEnrollment.secret, code, now, qBound(0, *m_timeWindowAttrPtr, 2), -1, matchedStep)){
		errorMessage = QStringLiteral("The code is wrong");
		return false;
	}

	const QByteArray key = m_secretKeyProviderCompPtr->GetSecretKey();
	const QByteArray encryptedSecret = imtcrypt::CAuthenticatedEncryption::Encrypt(key, pendingEnrollment.secret, userObjectId);
	const QByteArrayList codes = imtcrypt::CRecoveryCodes::GenerateCodes();
	const QByteArrayList codeHashes = HashRecoveryCodes(codes);
	if (encryptedSecret.isEmpty() || codes.isEmpty() || codeHashes.size() != codes.size()){
		errorMessage = QStringLiteral("The second factor could not be secured");
		return false;
	}

	istd::TUniqueInterfacePtr<IMfaCredential> credentialPtr = m_credentialFactoryCompPtr.CreateInstance();
	if (!credentialPtr.IsValid()){
		errorMessage = QStringLiteral("The second factor could not be created");
		return false;
	}

	credentialPtr->SetUserId(userObjectId);
	credentialPtr->SetEncryptedSecret(encryptedSecret);
	credentialPtr->SetEnrolledAt(QDateTime::fromSecsSinceEpoch(now, Qt::UTC));
	credentialPtr->SetLastUsedStep(matchedStep);
	credentialPtr->SetRecoveryCodeHashes(codeHashes);

	bool isRead = true;
	const bool isStored = LoadCredential(userObjectId, &isRead).IsValid();
	if (!isRead){
		errorMessage = QStringLiteral("The second factors cannot be read at the moment");
		return false;
	}

	if (!StoreCredential(userObjectId, *credentialPtr, !isStored)){
		errorMessage = QStringLiteral("The second factor could not be stored");
		return false;
	}

	m_pendingEnrollments.remove(userObjectId);
	recoveryCodes = codes;

	return true;
}


IMfaManager::VerificationResult CMfaManagerComp::VerifyCode(const QByteArray& userObjectId, const QByteArray& code)
{
	QMutexLocker locker(&m_mutex);

	bool isRead = true;
	istd::TUniqueInterfacePtr<IMfaCredential> credentialPtr = LoadCredential(userObjectId, &isRead);
	if (!credentialPtr.IsValid()){
		return isRead ? VR_NOT_ENROLLED : VR_UNAVAILABLE;
	}

	const QByteArray normalizedCode = imtcrypt::CRecoveryCodes::NormalizeCode(code);
	if (normalizedCode.size() == imtcrypt::CRecoveryCodes::CODE_LENGTH){
		QByteArrayList codeHashes = credentialPtr->GetRecoveryCodeHashes();
		for (int index = 0; index < codeHashes.size(); ++index){
			if (imtcrypt::CRecoveryCodes::VerifyCode(normalizedCode, codeHashes[index])){
				// Used up: the sign-in is accepted only if the code is removed from the storage
				codeHashes.removeAt(index);
				credentialPtr->SetRecoveryCodeHashes(codeHashes);
				if (!StoreCredential(userObjectId, *credentialPtr, false)){
					SendErrorMessage(0, QStringLiteral("A used recovery code could not be removed; the sign-in is refused"), "CMfaManagerComp");

					return VR_UNAVAILABLE;
				}

				return VR_RECOVERY_CODE_ACCEPTED;
			}
		}

		return VR_REJECTED;
	}

	const QByteArray key = m_secretKeyProviderCompPtr->GetSecretKey();
	if (key.isEmpty()){
		return VR_UNAVAILABLE;
	}

	QByteArray secret;
	if (!imtcrypt::CAuthenticatedEncryption::Decrypt(key, credentialPtr->GetEncryptedSecret(), userObjectId, secret)){
		SendErrorMessage(0, QStringLiteral("The secret of a second factor could not be decrypted (wrong key or changed data)"), "CMfaManagerComp");

		return VR_UNAVAILABLE;
	}

	qint64 matchedStep = -1;
	const bool isAccepted = imtcrypt::CTotp::VerifyCode(
				secret,
				code,
				GetCurrentTime(),
				qBound(0, *m_timeWindowAttrPtr, 2),
				credentialPtr->GetLastUsedStep(),
				matchedStep);
	secret.fill('\0');

	if (!isAccepted){
		return VR_REJECTED;
	}

	// The step is stored before the code is accepted, so the code cannot be used again
	credentialPtr->SetLastUsedStep(matchedStep);
	if (!StoreCredential(userObjectId, *credentialPtr, false)){
		SendErrorMessage(0, QStringLiteral("The use of a one-time password could not be stored; the sign-in is refused"), "CMfaManagerComp");

		return VR_UNAVAILABLE;
	}

	return VR_ACCEPTED;
}


bool CMfaManagerComp::RegenerateRecoveryCodes(const QByteArray& userObjectId, QByteArrayList& recoveryCodes, QString& errorMessage)
{
	QMutexLocker locker(&m_mutex);

	bool isRead = true;
	istd::TUniqueInterfacePtr<IMfaCredential> credentialPtr = LoadCredential(userObjectId, &isRead);
	if (!credentialPtr.IsValid()){
		errorMessage = isRead ? QStringLiteral("No second factor is set up for this user") : QStringLiteral("The second factors cannot be read at the moment");
		return false;
	}

	const QByteArrayList codes = imtcrypt::CRecoveryCodes::GenerateCodes();
	const QByteArrayList codeHashes = HashRecoveryCodes(codes);
	if (codes.isEmpty() || codeHashes.size() != codes.size()){
		errorMessage = QStringLiteral("No recovery codes could be created");
		return false;
	}

	credentialPtr->SetRecoveryCodeHashes(codeHashes);
	if (!StoreCredential(userObjectId, *credentialPtr, false)){
		errorMessage = QStringLiteral("The recovery codes could not be stored");
		return false;
	}

	recoveryCodes = codes;

	return true;
}


bool CMfaManagerComp::RemoveEnrollment(const QByteArray& userObjectId, QString& errorMessage)
{
	QMutexLocker locker(&m_mutex);

	m_pendingEnrollments.remove(userObjectId);

	// An entry that cannot be read is removed too: the reset is the way out of a damaged second factor
	bool isRead = true;
	if (!LoadCredential(userObjectId, &isRead).IsValid() && isRead){
		return true;
	}

	if (!m_credentialCollectionCompPtr->RemoveElements(imtbase::IObjectCollection::Ids() << userObjectId)){
		errorMessage = QStringLiteral("The second factor could not be removed");
		return false;
	}

	return true;
}


qint64 CMfaManagerComp::GetCurrentTime() const
{
	return QDateTime::currentSecsSinceEpoch();
}


// private methods

istd::TUniqueInterfacePtr<IMfaCredential> CMfaManagerComp::LoadCredential(const QByteArray& userObjectId, bool* isReadPtr) const
{
	if (isReadPtr != nullptr){
		*isReadPtr = true;
	}

	if (userObjectId.isEmpty()){
		return istd::TUniqueInterfacePtr<IMfaCredential>();
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_credentialCollectionCompPtr->GetObjectData(userObjectId, dataPtr) || !dataPtr.IsValid()){
		// GetObjectData does not tell a missing row from a failed query: a read of one row of the table does
		ilog::CMessageContainer readErrors;
		m_credentialCollectionCompPtr->GetElementIds(0, 1, nullptr, &readErrors);
		if (readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
			SendErrorMessage(0, QStringLiteral("The second factors cannot be read"), "CMfaManagerComp");
			if (isReadPtr != nullptr){
				*isReadPtr = false;
			}
		}

		return istd::TUniqueInterfacePtr<IMfaCredential>();
	}

	const IMfaCredential* storedPtr = dynamic_cast<const IMfaCredential*>(dataPtr.GetPtr());

	// A collection that ignores the ID must not hand out the second factor of another user.
	// Such an entry is no proof that the user has none, so the read counts as failed.
	istd::TUniqueInterfacePtr<IMfaCredential> retVal;
	if (storedPtr != nullptr && storedPtr->GetUserId() == userObjectId){
		retVal = m_credentialFactoryCompPtr.CreateInstance();
		if (retVal.IsValid() && !retVal->CopyFrom(*storedPtr)){
			retVal.Reset();
		}
	}

	if (!retVal.IsValid()){
		SendErrorMessage(0, QStringLiteral("The stored second factor of '%1' is not usable").arg(QString::fromUtf8(userObjectId)), "CMfaManagerComp");
		if (isReadPtr != nullptr){
			*isReadPtr = false;
		}
	}

	return retVal;
}


bool CMfaManagerComp::StoreCredential(const QByteArray& userObjectId, const IMfaCredential& credential, bool isNew)
{
	if (isNew){
		const QByteArray objectId = m_credentialCollectionCompPtr->InsertNewObject(*m_credentialTypeIdAttrPtr, QString(), QString(), &credential, userObjectId);

		return objectId == userObjectId;
	}

	return m_credentialCollectionCompPtr->SetObjectData(userObjectId, credential);
}


QByteArrayList CMfaManagerComp::HashRecoveryCodes(const QByteArrayList& codes)
{
	QByteArrayList retVal;
	for (const QByteArray& code : codes){
		const QByteArray hash = imtcrypt::CRecoveryCodes::HashCode(code);
		if (hash.isEmpty()){
			return QByteArrayList();
		}

		retVal.append(hash);
	}

	return retVal;
}


} // namespace imtauth


