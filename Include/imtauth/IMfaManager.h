// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArrayList>
#include <QtCore/QDateTime>

// ACF includes
#include <istd/IPolymorphic.h>


namespace imtauth
{


class IUserInfo;


/**
	Second factor of the sign-in with a password: time-based one-time passwords (TOTP, RFC 6238) of an
	authenticator app and one-time recovery codes.

	\ingroup Authentication
*/
class IMfaManager: virtual public istd::IPolymorphic
{
public:
	enum VerificationResult
	{
		/// A one-time password of the app was accepted
		VR_ACCEPTED,
		/// A recovery code was accepted and is used up
		VR_RECOVERY_CODE_ACCEPTED,
		/// Wrong, already used or malformed code
		VR_REJECTED,
		/// The user has no second factor
		VR_NOT_ENROLLED,
		/// The check could not be made (no key, storage error): the sign-in must be refused
		VR_UNAVAILABLE
	};

	enum EnrollmentResult
	{
		/// The second factor is active
		ER_COMPLETED,
		/// The code is wrong: a failed attempt of the sign-in
		ER_REJECTED,
		/// No enrollment is waiting, the user has a second factor already, or it could not be stored
		ER_FAILED
	};

	struct Status
	{
		bool isEnrolled = false;
		bool isRequired = false;
		int recoveryCodesLeft = 0;
		QDateTime enrolledAt;
		/// False if the storage could not be read: then isEnrolled says nothing
		bool isRead = true;
	};

	/**
		\param userObjectId	Object ID of the user in the user collection.
	*/
	virtual Status GetStatus(const QByteArray& userObjectId, const IUserInfo& userInfo) const = 0;

	/**
		Whether the user has a second factor.
		\param isReadPtr	Set to false if the storage could not be read; then the result is false but says nothing.
	*/
	virtual bool IsEnrolled(const QByteArray& userObjectId, bool* isReadPtr = nullptr) const = 0;

	/**
		Whether the user must have a second factor before he can sign in with a password.
	*/
	virtual bool IsRequired(const IUserInfo& userInfo) const = 0;

	/**
		Start an enrollment: a new secret that the user adds to his authenticator app. It is kept for a short time
		until CompleteEnrollment confirms it with a code.
		\param accountName	Name shown in the app, mostly the login.
	*/
	virtual bool BeginEnrollment(
				const QByteArray& userObjectId,
				const QString& accountName,
				QByteArray& secretBase32,
				QString& otpAuthUri,
				QString& errorMessage) = 0;

	/**
		Finish an enrollment with a code of the app. The second factor is then active.
		An existing second factor is never replaced: it must be removed first.
		\param recoveryCodes	New recovery codes, shown to the user once.
	*/
	virtual EnrollmentResult CompleteEnrollment(
				const QByteArray& userObjectId,
				const QByteArray& code,
				QByteArrayList& recoveryCodes,
				QString& errorMessage) = 0;

	/**
		Check a one-time password or a recovery code. An accepted code cannot be used again.
	*/
	virtual VerificationResult VerifyCode(const QByteArray& userObjectId, const QByteArray& code) = 0;

	/**
		Replace the recovery codes by new ones.
	*/
	virtual bool RegenerateRecoveryCodes(const QByteArray& userObjectId, QByteArrayList& recoveryCodes, QString& errorMessage) = 0;

	/**
		Remove the second factor of a user (by himself after a check, or by an administrator).
	*/
	virtual bool RemoveEnrollment(const QByteArray& userObjectId, QString& errorMessage) = 0;
};


} // namespace imtauth


