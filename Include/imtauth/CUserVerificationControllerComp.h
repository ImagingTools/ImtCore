// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QThread>

// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/IUserVerificationController.h>


namespace imtauth
{


class CUserVerificationControllerComp: public icomp::CComponentBase, virtual public IUserVerificationController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CUserVerificationControllerComp);
		I_REGISTER_INTERFACE(IUserVerificationController);
		I_ASSIGN(m_userVerificationCollectionCompPtr, "UserVerificationCollection", "User verification collection", false, "UserVerificationCollection");
		I_ASSIGN(m_codeValidityPeriodAttrPtr, "CodeValidityPeriod", "Code validity period (in secs)", false, 180);
		I_ASSIGN(m_limitWindowAttrPtr, "LimitWindow", "Period of the limits on codes and wrong codes of an account (in secs)", false, 3600);
		I_ASSIGN(m_maxCodesPerWindowAttrPtr, "MaxCodesPerWindow", "Codes sent for one account within the limit window", false, 5);
		I_ASSIGN(m_maxFailedAttemptsPerWindowAttrPtr, "MaxFailedAttemptsPerWindow", "Wrong codes for one account within the limit window, whatever code they were entered for", false, 10);
		I_ASSIGN(m_sharedControllerCompPtr, "SharedController", "Controller that does the work for all the request handlers of a server. When it is set, this instance only passes the calls to it. It is needed because every worker has its own handler tree: limits, blocks and single use of a code are kept by one controller only", false, "SharedController");
	I_END_COMPONENT;

	CUserVerificationControllerComp();

	// reimplemented (imtauth::IUserVerificationController)
	virtual const imtauth::IUserVerification* GetVerificationData(const QByteArray& verificationId) const override;
	virtual bool GenerateVerificationData(const QByteArray& userId, imtauth::IUserVerification* userVerificationPtr = nullptr) override;
	virtual bool VerifyUser(const QByteArray& userId, const QByteArray& verificationCode) const override;
	virtual bool RemoveVerificationData(const QByteArray& userId) override;
	virtual bool ConsumeVerification(const QByteArray& userId, const QByteArray& verificationCode) override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

private:
	int GenerateCode(int min, int max) const;
	/// VerifyUser for a caller that holds m_lifecycleMutex.
	bool VerifyLocked(const QByteArray& userId, const QByteArray& verificationCode) const;
	/// A code that could not be removed stays blocked, so it cannot be used or guessed again. The caller holds m_lifecycleMutex.
	bool RemoveVerification(const QByteArray& userId) const;
	/// Drops the events older than the limit window. The caller holds m_lifecycleMutex.
	void PruneLimitEvents(qint64 nowMs) const;
	/// Removes the expired codes. Returns false if there were no codes, a failed read returns true: the check must go on.
	bool RemoveExpiredVerifications() const;

	class CheckExpiredVerificationDataThread: public QThread
	{
	public:
		CheckExpiredVerificationDataThread(CUserVerificationControllerComp& parent);
		void Start();
	protected:
		// reimplemented (QThread)
		virtual void run() override;

	private:
		CUserVerificationControllerComp& m_parent;
	};

private:
	I_REF(imtbase::IObjectCollection, m_userVerificationCollectionCompPtr);
	I_ATTR(int, m_codeValidityPeriodAttrPtr);
	I_ATTR(int, m_limitWindowAttrPtr);
	I_ATTR(int, m_maxCodesPerWindowAttrPtr);
	I_ATTR(int, m_maxFailedAttemptsPerWindowAttrPtr);
	I_REF(imtauth::IUserVerificationController, m_sharedControllerCompPtr);

private:
	CheckExpiredVerificationDataThread m_checkExpiredVerificationDataThread;

	// A code is generated, checked, counted, consumed and removed one step at a time: a check between the read of a code and its
	// removal could otherwise lift a block set meanwhile, or remove a code generated meanwhile
	mutable QMutex m_lifecycleMutex;
	mutable QHash<QByteArray, int> m_failedAttempts;
	/// userId -> times of the codes sent and of the wrong codes within the limit window; a new code does not reset them
	mutable QHash<QByteArray, QList<qint64>> m_issuedCodeTimes;
	mutable QHash<QByteArray, QList<qint64>> m_failedAttemptTimes;
};



} // namespace imtauth


