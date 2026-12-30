// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <icomp/CComponentBase.h>

// ImtCore includes
#include <imtauth/IMfaManager.h>


/**
	Second factor of the users in m_enrolledUserIds, the code "123456" is right; m_isRequired requires one for everybody.
*/
class CTestMfaManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::IMfaManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestMfaManagerComp);
		I_REGISTER_INTERFACE(imtauth::IMfaManager);
	I_END_COMPONENT;

	// reimplemented (imtauth::IMfaManager)
	virtual Status GetStatus(const QByteArray& userObjectId, const imtauth::IUserInfo& userInfo) const override
	{
		Status status;
		status.isEnrolled = IsEnrolled(userObjectId);
		status.isRequired = IsRequired(userInfo);

		return status;
	}

	virtual bool IsEnrolled(const QByteArray& userObjectId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isReadFailing;
		}

		return !m_isReadFailing && m_enrolledUserIds.contains(userObjectId);
	}

	virtual bool IsRequired(const imtauth::IUserInfo& /*userInfo*/) const override
	{
		return m_isRequired;
	}

	virtual bool BeginEnrollment(const QByteArray& /*userObjectId*/, const QString& /*accountName*/, QByteArray& /*secretBase32*/, QString& /*otpAuthUri*/, QString& /*errorMessage*/) override
	{
		return false;
	}

	virtual EnrollmentResult CompleteEnrollment(const QByteArray& /*userObjectId*/, const QByteArray& /*code*/, QByteArrayList& /*recoveryCodes*/, QString& /*errorMessage*/) override
	{
		return ER_FAILED;
	}

	virtual VerificationResult VerifyCode(const QByteArray& userObjectId, const QByteArray& code) override
	{
		++m_verifyCount;

		if (!m_enrolledUserIds.contains(userObjectId)){
			return VR_NOT_ENROLLED;
		}

		return code == QByteArrayLiteral("123456") ? VR_ACCEPTED : VR_REJECTED;
	}

	virtual bool RegenerateRecoveryCodes(const QByteArray& /*userObjectId*/, QByteArrayList& /*recoveryCodes*/, QString& /*errorMessage*/) override
	{
		return false;
	}

	virtual bool RemoveEnrollment(const QByteArray& /*userObjectId*/, QString& /*errorMessage*/) override
	{
		return false;
	}

	QByteArrayList m_enrolledUserIds;
	bool m_isRequired = false;
	bool m_isReadFailing = false;
	int m_verifyCount = 0;
};


