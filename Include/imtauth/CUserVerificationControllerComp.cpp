// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CUserVerificationControllerComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QUuid>
#include <QtCore/QDebug>
#include <QtCore/QRandomGenerator>

// ACF includes
#include <ilog/CMessageContainer.h>

// ImtCore includes
#include <imtauth/CUserVerification.h>
#include <imtcol/ReadObjectsById.h>


namespace imtauth
{


namespace
{


// Wrong codes after which a verification ends
constexpr int s_maxFailedAttempts = 5;

// Codes checked for expiration while the other operations wait
constexpr qsizetype s_expirationPortionSize = 128;


} // anonymous namespace


// public methods

CUserVerificationControllerComp::CUserVerificationControllerComp()
	:m_checkExpiredVerificationDataThread(*this)
{
}


// reimplemented (imtauth::IUserVerificationController)

const imtauth::IUserVerification* CUserVerificationControllerComp::GetVerificationData(const QByteArray& verificationId) const
{
	if (m_sharedControllerCompPtr.IsValid()){
		return m_sharedControllerCompPtr->GetVerificationData(verificationId);
	}

	if (!m_userVerificationCollectionCompPtr.IsValid()){
		return nullptr;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userVerificationCollectionCompPtr->GetObjectData(verificationId, dataPtr)){
		if (dataPtr.IsValid()){
			istd::TUniqueInterfacePtr<const imtauth::IUserVerification> userVerificationInfoPtr;
			userVerificationInfoPtr.MoveCastedPtr(dataPtr->CloneMe());

			return userVerificationInfoPtr.PopInterfacePtr();
		}
	}

	return nullptr;
}


bool CUserVerificationControllerComp::GenerateVerificationData(const QByteArray& userId, imtauth::IUserVerification* outputUserVerificationPtr)
{
	if (m_sharedControllerCompPtr.IsValid()){
		return m_sharedControllerCompPtr->GenerateVerificationData(userId, outputUserVerificationPtr);
	}

	QMutexLocker locker(&m_lifecycleMutex);

	if (m_userVerificationCollectionCompPtr.IsValid()){
		const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
		PruneLimitEvents(nowMs);

		// Each code is another chance to guess one: the codes of an account and its wrong codes are limited per window
		const int maxCodes = m_maxCodesPerWindowAttrPtr.IsValid() ? *m_maxCodesPerWindowAttrPtr : 5;
		const int maxFailedAttempts = m_maxFailedAttemptsPerWindowAttrPtr.IsValid() ? *m_maxFailedAttemptsPerWindowAttrPtr : 10;
		if (m_issuedCodeTimes.value(userId).size() >= maxCodes || m_failedAttemptTimes.value(userId).size() >= maxFailedAttempts){
			return false;
		}

		// A new code replaces the previous one and its wrong attempts
		if (!RemoveVerification(userId)){
			return false;
		}

		istd::TDelPtr<imtauth::CIdentifiableUserVerificationInfo> userVerificationInfoPtr;
		userVerificationInfoPtr.SetPtr(new imtauth::CIdentifiableUserVerificationInfo);

		userVerificationInfoPtr->SetObjectUuid(userId);
		userVerificationInfoPtr->SetUserId(userId);

		int code = GenerateCode(100000, 1000000);
		userVerificationInfoPtr->SetVerificationCode(QString::number(code).toUtf8());

		QDateTime currentDate = QDateTime::currentDateTime();
		userVerificationInfoPtr->SetCreationDate(currentDate);

		QDateTime expirationDate = currentDate.addSecs(*m_codeValidityPeriodAttrPtr);
		qDebug() << "expirationDate" << expirationDate.toString();
		userVerificationInfoPtr->SetExpirationDate(expirationDate);

		if (m_userVerificationCollectionCompPtr->InsertNewObject("UserVerification", "", "", userVerificationInfoPtr.GetPtr(), userId).isEmpty()){
			return false;
		}

		m_issuedCodeTimes[userId] << nowMs;

		if (outputUserVerificationPtr != nullptr){
			outputUserVerificationPtr->CopyFrom(*userVerificationInfoPtr.GetPtr());
		}

		if (!m_checkExpiredVerificationDataThread.isRunning()){
			m_checkExpiredVerificationDataThread.Start();
		}

		return true;
	}

	return false;
}


bool CUserVerificationControllerComp::VerifyUser(const QByteArray& userId, const QByteArray& verificationCode) const
{
	if (m_sharedControllerCompPtr.IsValid()){
		return m_sharedControllerCompPtr->VerifyUser(userId, verificationCode);
	}

	QMutexLocker locker(&m_lifecycleMutex);

	return VerifyLocked(userId, verificationCode);
}


bool CUserVerificationControllerComp::RemoveVerificationData(const QByteArray& userId)
{
	if (m_sharedControllerCompPtr.IsValid()){
		return m_sharedControllerCompPtr->RemoveVerificationData(userId);
	}

	QMutexLocker locker(&m_lifecycleMutex);

	return RemoveVerification(userId);
}


bool CUserVerificationControllerComp::ConsumeVerification(const QByteArray& userId, const QByteArray& verificationCode)
{
	if (m_sharedControllerCompPtr.IsValid()){
		return m_sharedControllerCompPtr->ConsumeVerification(userId, verificationCode);
	}

	QMutexLocker locker(&m_lifecycleMutex);

	return VerifyLocked(userId, verificationCode) && RemoveVerification(userId);
}


// reimplemented (icomp::CComponentBase)

void CUserVerificationControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
}


void CUserVerificationControllerComp::OnComponentDestroyed()
{
	m_checkExpiredVerificationDataThread.requestInterruption();
	m_checkExpiredVerificationDataThread.wait();

	BaseClass::OnComponentDestroyed();
}

// private methods

bool CUserVerificationControllerComp::VerifyLocked(const QByteArray& userId, const QByteArray& verificationCode) const
{
	istd::TDelPtr<const imtauth::IUserVerification> userVerificationInfoPtr = GetVerificationData(userId);
	if (!userVerificationInfoPtr.IsValid() || userVerificationInfoPtr->GetUserId() != userId || userVerificationInfoPtr->IsExpired()){
		return false;
	}

	const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
	PruneLimitEvents(nowMs);

	const int maxFailedAttempts = m_maxFailedAttemptsPerWindowAttrPtr.IsValid() ? *m_maxFailedAttemptsPerWindowAttrPtr : 10;
	if (m_failedAttempts.value(userId) >= s_maxFailedAttempts || m_failedAttemptTimes.value(userId).size() >= maxFailedAttempts){
		return false;
	}

	if (!verificationCode.isEmpty() && userVerificationInfoPtr->GetVerificationCode() == verificationCode){
		m_failedAttempts.remove(userId);

		return true;
	}

	m_failedAttemptTimes[userId] << nowMs;
	if (++m_failedAttempts[userId] >= s_maxFailedAttempts || m_failedAttemptTimes.value(userId).size() >= maxFailedAttempts){
		RemoveVerification(userId);
	}

	return false;
}


bool CUserVerificationControllerComp::RemoveVerification(const QByteArray& userId) const
{
	if (!m_userVerificationCollectionCompPtr.IsValid() || userId.isEmpty()){
		return false;
	}

	// Removed by its id: a failed read is no proof that the code is gone
	if (!m_userVerificationCollectionCompPtr->RemoveElements({userId})){
		m_failedAttempts[userId] = s_maxFailedAttempts;

		return false;
	}

	m_failedAttempts.remove(userId);

	return true;
}


void CUserVerificationControllerComp::PruneLimitEvents(qint64 nowMs) const
{
	const qint64 windowMs = qint64(m_limitWindowAttrPtr.IsValid() ? *m_limitWindowAttrPtr : 3600) * 1000;
	for (QHash<QByteArray, QList<qint64>>* eventsPtr : {&m_issuedCodeTimes, &m_failedAttemptTimes}){
		for (auto iter = eventsPtr->begin(); iter != eventsPtr->end(); ){
			iter->removeIf([nowMs, windowMs](qint64 timeMs){ return nowMs - timeMs >= windowMs; });
			iter = iter->isEmpty() ? eventsPtr->erase(iter) : std::next(iter);
		}
	}
}


bool CUserVerificationControllerComp::RemoveExpiredVerifications() const
{
	ilog::CMessageContainer readMessages;
	const imtbase::ICollectionInfo::Ids ids = m_userVerificationCollectionCompPtr->GetElementIds(0, -1, nullptr, &readMessages);
	if (readMessages.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		// Unknown is not "no codes": the check goes on
		return true;
	}

	for (qsizetype offset = 0; offset < ids.size(); offset += s_expirationPortionSize){
		// Read and removed under the lock: a code generated in between is not expired
		QMutexLocker locker(&m_lifecycleMutex);

		imtbase::ICollectionInfo::Ids expiredIds;
		const QHash<QByteArray, imtbase::IObjectCollection::DataPtr> dataPtrs = imtcol::ReadObjectsById(*m_userVerificationCollectionCompPtr, ids.mid(offset, s_expirationPortionSize));
		for (auto it = dataPtrs.cbegin(); it != dataPtrs.cend(); ++it){
			const imtauth::IUserVerification* userVerificationInfoPtr = dynamic_cast<const imtauth::IUserVerification*>(it.value().GetPtr());
			if (userVerificationInfoPtr != nullptr && userVerificationInfoPtr->IsExpired()){
				expiredIds << it.key();
			}
		}

		if (!expiredIds.isEmpty()){
			m_userVerificationCollectionCompPtr->RemoveElements(expiredIds);
		}
	}

	return !ids.isEmpty();
}


int CUserVerificationControllerComp::GenerateCode(int min, int max) const
{
	// The code proves the account: it comes from the cryptographically secure generator, not from a seeded one
	return QRandomGenerator::system()->bounded(min, max);
}


// public methods of the embedded class CheckExpiredVerificationDataThread

CUserVerificationControllerComp::CheckExpiredVerificationDataThread::CheckExpiredVerificationDataThread(CUserVerificationControllerComp& parent)
	:m_parent(parent)
{
}


void CUserVerificationControllerComp::CheckExpiredVerificationDataThread::Start()
{
	QThread::start();
}


// protected methods of the embedded class CheckExpiredVerificationDataThread

// reimplemented (QThread)

void CUserVerificationControllerComp::CheckExpiredVerificationDataThread::run()
{
	int interval = 5;
	if (!m_parent.m_userVerificationCollectionCompPtr.IsValid()){
		return;
	}

	while (!isInterruptionRequested()){
		if (!m_parent.RemoveExpiredVerifications()){
			return;
		}

		int count = interval;
		while (count-- > 0){
			if (isInterruptionRequested()){
				return;
			}

			sleep(1);
		}
	}
}


} // namespace imtauth

