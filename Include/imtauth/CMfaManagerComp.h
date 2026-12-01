// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMap>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iprm/IEnableableParam.h>

// ImtCore includes
#include <imtauth/IMfaManager.h>
#include <imtauth/IMfaCredential.h>
#include <imtauth/IMfaCredentialPersistence.h>
#include <imtbase/IObjectCollection.h>
#include <imtcrypt/ISecretKeyProvider.h>


namespace imtauth
{


/**
	Second factor with TOTP (imtcrypt::CTotp) and recovery codes (imtcrypt::CRecoveryCodes).

	- The secret is stored encrypted with the key of the server (AES-256-GCM, the object ID of the user as
	  associated data), in the collection MfaCredentialCollection under the object ID of the user.
	- A code of the app is accepted within one step (30 s) before and after the current time, and once only:
	  a used code is accepted only if its use is stored by a conditional update (MfaCredentialPersistence) on the
	  revision that was read, so servers sharing the storage cannot accept it twice.
	- An enrollment is stored by an insert only and never replaces an existing second factor.
	- A second factor is required for administrators (IsAdmin, or the superuser) and, if set, for all users.
	- Without the key of the server no code is accepted and no enrollment is made (fail closed).

	\ingroup Authentication
*/
class CMfaManagerComp:
			public ilog::CLoggerComponentBase,
			virtual public IMfaManager
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CMfaManagerComp);
		I_REGISTER_INTERFACE(IMfaManager);
		I_ASSIGN(m_credentialCollectionCompPtr, "MfaCredentialCollection", "Collection of the second factors, keyed by the object ID of the user", true, "MfaCredentialCollection");
		I_ASSIGN(m_credentialPersistenceCompPtr, "MfaCredentialPersistence", "Conditional update of the stored second factors", true, "MfaCredentialPersistence");
		I_ASSIGN(m_credentialFactoryCompPtr, "MfaCredentialFactory", "Factory of the stored second factors", true, "MfaCredential");
		I_ASSIGN(m_secretKeyProviderCompPtr, "SecretKeyProvider", "Key of the server for the encryption of the secrets", true, "SecretKeyProvider");
		I_ASSIGN(m_issuerAttrPtr, "Issuer", "Issuer shown in the authenticator app", true, "ImtCore");
		I_ASSIGN(m_credentialTypeIdAttrPtr, "CredentialTypeId", "Type ID of the second factors in the collection", true, "MfaCredential");
		I_ASSIGN(m_requiredForAdministratorsAttrPtr, "RequiredForAdministrators", "Administrators and the superuser must have a second factor", true, true);
		I_ASSIGN(m_requiredForAdministratorsParamCompPtr, "RequiredForAdministratorsParam", "Setting of the server overriding RequiredForAdministrators", false, "RequiredForAdministratorsParam");
		I_ASSIGN(m_requiredForAllAttrPtr, "RequiredForAll", "Every user must have a second factor", true, false);
		I_ASSIGN(m_requiredForAllParamCompPtr, "RequiredForAllParam", "Setting of the server overriding RequiredForAll", false, "RequiredForAllParam");
		I_ASSIGN(m_superuserIdAttrPtr, "SuperuserId", "Login of the superuser, who counts as an administrator", true, "su");
		I_ASSIGN(m_timeWindowAttrPtr, "TimeWindow", "Accepted time steps (30 s) before and after the current one, 0-2", true, 1);
	I_END_COMPONENT;

	CMfaManagerComp();

	// reimplemented (IMfaManager)
	virtual Status GetStatus(const QByteArray& userObjectId, const IUserInfo& userInfo) const override;
	virtual bool IsEnrolled(const QByteArray& userObjectId, bool* isReadPtr = nullptr) const override;
	virtual bool IsRequired(const IUserInfo& userInfo) const override;
	virtual bool BeginEnrollment(
				const QByteArray& userObjectId,
				const QString& accountName,
				QByteArray& secretBase32,
				QString& otpAuthUri,
				QString& errorMessage) override;
	virtual EnrollmentResult CompleteEnrollment(
				const QByteArray& userObjectId,
				const QByteArray& code,
				QByteArrayList& recoveryCodes,
				QString& errorMessage) override;
	virtual VerificationResult VerifyCode(const QByteArray& userObjectId, const QByteArray& code) override;
	virtual bool RegenerateRecoveryCodes(const QByteArray& userObjectId, QByteArrayList& recoveryCodes, QString& errorMessage) override;
	virtual bool RemoveEnrollment(const QByteArray& userObjectId, QString& errorMessage) override;

	/**
		Current Unix time; a test may replace it.
	*/
	virtual qint64 GetCurrentTime() const;

	enum
	{
		/// Seconds an enrollment waits for its confirmation
		ENROLLMENT_TIMEOUT = 10 * 60
	};

private:
	struct PendingEnrollment
	{
		QByteArray secret;
		qint64 expiresAt = 0;
	};

	/**
		Stored second factor of the user.
		\param isReadPtr	Set to false if the storage could not be read or holds an unusable entry, so a missing
							second factor is not taken for "not set up".
	*/
	istd::TUniqueInterfacePtr<IMfaCredential> LoadCredential(const QByteArray& userObjectId, bool* isReadPtr = nullptr) const;

	/**
		Store a new second factor; fails if the user has one already.
	*/
	bool InsertCredential(const QByteArray& userObjectId, const IMfaCredential& credential);

	/**
		Store the changed second factor, only if the stored one still has the revision it was read with.
	*/
	IMfaCredentialPersistence::UpdateResult UpdateCredential(const QByteArray& userObjectId, IMfaCredential& credential);
	static QByteArrayList HashRecoveryCodes(const QByteArrayList& codes);

	I_REF(imtbase::IObjectCollection, m_credentialCollectionCompPtr);
	I_REF(IMfaCredentialPersistence, m_credentialPersistenceCompPtr);
	I_FACT(IMfaCredential, m_credentialFactoryCompPtr);
	I_REF(imtcrypt::ISecretKeyProvider, m_secretKeyProviderCompPtr);
	I_ATTR(QString, m_issuerAttrPtr);
	I_ATTR(QByteArray, m_credentialTypeIdAttrPtr);
	I_ATTR(bool, m_requiredForAdministratorsAttrPtr);
	I_REF(iprm::IEnableableParam, m_requiredForAdministratorsParamCompPtr);
	I_ATTR(bool, m_requiredForAllAttrPtr);
	I_REF(iprm::IEnableableParam, m_requiredForAllParamCompPtr);
	I_ATTR(QByteArray, m_superuserIdAttrPtr);
	I_ATTR(int, m_timeWindowAttrPtr);

	/// Serializes verifications, so a code cannot be accepted twice by parallel requests
	mutable QMutex m_mutex;
	QMap<QByteArray, PendingEnrollment> m_pendingEnrollments;
};


} // namespace imtauth


