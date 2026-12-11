// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QAtomicInt>
#include <QtCore/QHash>
#include <QtCore/QMutex>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/ICredentialController.h>
#include <imtauth/IAccountLockoutController.h>
#include <imtauth/IPasswordPolicy.h>
#include <imtauth/ISecurityAuditLog.h>
#include <imtauth/ISetupTokenController.h>
#include <imtauth/IUserVerificationController.h>
#include <imtauthgql/CUserControllerCompBase.h>
#include <imtauthgql/CUserRepresentationController.h>
#include <imtcrypt/IHashGenerator.h>
#include <imtcrypt/IPasswordHasher.h>
#include <imtauth/IUserVerificationCodeSender.h>
#include <imtdb/IDatabaseServerConnectionChecker.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users_fwd.h>


namespace imtauthgql
{


class CUserControllerComp: public CUserControllerCompBase
{
public:
	typedef CUserControllerCompBase BaseClass;

	I_BEGIN_COMPONENT(CUserControllerComp);
		I_ASSIGN(m_userVerificationControllerCompPtr, "UserVerificationController", "User verification controller", true, "UserVerificationController");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "User collection", true, "UserCollection");
		I_ASSIGN(m_roleCollectionCompPtr, "RoleCollection", "Role collection", false, "RoleCollection");
		I_ASSIGN(m_hashCalculatorCompPtr, "HashCalculator", "Generator of the hashes of the older format (MD5 of login and password), used without a password hasher", false, "HashCalculator");
		I_ASSIGN(m_passwordHasherCompPtr, "PasswordHasher", "Password hashing (salted PBKDF2) of new passwords", false, "PasswordHasher");
		I_ASSIGN(m_securityAuditLogCompPtr, "SecurityAuditLog", "Security audit trail: password changes, registrations, superuser creation", false, "SecurityAuditLog");
		I_ASSIGN(m_setupTokenCompPtr, "SetupToken", "Token required to create the first superuser; without it the setup is open to anybody who reaches the server", false, "SetupToken");
		I_ASSIGN(m_credentialControllerCompPtr, "CredentialController", "Credential controller", true, "CredentialController");
		I_ASSIGN(m_userFactoryCompPtr, "UserFactory", "User factory", true, "UserFactory");
		I_ASSIGN(m_userOperationContextControllerCompPtr, "UserOperationContextController", "User operation context controller", false, "UserOperationContextController");
		I_ASSIGN(m_userVerificationCodeSenderCompPtr, "UserVerificationCodeSender", "User verification code sender", false, "UserVerificationCodeSender");
		I_ASSIGN(m_databaseConnectionCheckerCompPtr, "DatabaseConnectionChecker", "Database connection checker", false, "DatabaseConnectionChecker");
		I_ASSIGN(m_accountLockoutControllerCompPtr, "AccountLockoutController", "Account lockout controller used to unlock accounts locked after consecutive invalid access attempts", false, "AccountLockoutController");
		I_ASSIGN(m_passwordPolicyCompPtr, "PasswordPolicy", "Password policy for strength, history and lifetime checks", false, "PasswordPolicy");
	I_END_COMPONENT;

protected:
	// reimplemented (sdl::V1_0::imtauth::CUsersGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CChangePasswordPayload OnChangePassword(
				const sdl::V1_0::imtauth::CChangePasswordGqlRequest& changePasswordRequest,
				const imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CRegisterUserPayload OnRegisterUser(
				const sdl::V1_0::imtauth::CRegisterUserGqlRequest& registerUserRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CConfirmRegistrationPayload OnConfirmRegistration(
				const sdl::V1_0::imtauth::CConfirmRegistrationGqlRequest& confirmRegistrationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CCheckEmailPayload OnCheckEmail(
				const sdl::V1_0::imtauth::CCheckEmailGqlRequest& checkEmailRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CSendEmailCodePayload OnSendEmailCode(
				const sdl::V1_0::imtauth::CSendEmailCodeGqlRequest& sendEmailCodeRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CCheckEmailCodePayload OnCheckEmailCode(
				const sdl::V1_0::imtauth::CCheckEmailCodeGqlRequest& checkEmailCodeRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CCheckSuperuserPayload OnCheckSuperuserExists(
				const sdl::V1_0::imtauth::CCheckSuperuserExistsGqlRequest& checkSuperuserExistsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CCreateSuperuserPayload OnCreateSuperuser(
				const sdl::V1_0::imtauth::CCreateSuperuserGqlRequest& createSuperuserRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUserObjectId OnGetUserObjectId(
				const sdl::V1_0::imtauth::CGetUserObjectIdGqlRequest& getUserObjectIdRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUnlockUserPayload OnUnlockUser(
				const sdl::V1_0::imtauth::CUnlockUserGqlRequest& unlockUserRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CPasswordPolicyPayload OnGetPasswordPolicy(
				const sdl::V1_0::imtauth::CGetPasswordPolicyGqlRequest& getPasswordPolicyRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)
	virtual bool CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

private:
	sdl::V1_0::imtauth::CChangePasswordPayload CreateChangePasswordFailure(
				const QString& message,
				const QStringList& violatedRuleIds) const;
	bool SendUserCode(const QByteArray& userId, const imtauth::IUserInfo& userInfo) const;
	imtauth::IUserInfoSharedPtr GetUserInfoByLogin(const QByteArray& login) const;
	QByteArray GetUserIdByLogin(const QByteArray& login) const;
	// The password recovery names the account by its e-mail or login, like a sign-in
	QByteArray GetUserIdByLoginOrEmail(const QByteArray& loginOrEmail) const;
	/// Gives the new account its default role, stores it and reports it; returns its ID or an empty ID
	QByteArray InsertRegisteredUser(imtauth::IUserInfo& userInfo, const QByteArray& userId, const QByteArray& productId, const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const;
	/// Keeps the account until the code sent to its e-mail is confirmed; an e-mail in use gets a notice instead of a code
	sdl::V1_0::imtauth::CRegisterUserPayload BeginRegistration(imtauth::IUserInfoSharedPtr userInfoPtr, const QByteArray& productId, QString& errorMessage) const;
	void PrunePendingRegistrations(qint64 nowMs) const;

	struct PendingRegistration
	{
		imtauth::IUserInfoSharedPtr userPtr;
		QByteArray productId;
		/// Key of the code in the verification controller, one per e-mail
		QByteArray verificationId;
		/// The e-mail is in use: no code was sent, and no code confirms it
		bool isDecoy = false;
		qint64 expiresAtMs = 0;
	};

	mutable QMutex m_pendingRegistrationsMutex;
	/// registrationId -> the account waiting for the code
	mutable QHash<QByteArray, PendingRegistration> m_pendingRegistrations;

private:
	I_REF(imtauth::IUserVerificationController, m_userVerificationControllerCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_roleCollectionCompPtr);
	I_REF(imtcrypt::IHashGenerator, m_hashCalculatorCompPtr);
	I_REF(imtcrypt::IPasswordHasher, m_passwordHasherCompPtr);
	I_REF(imtauth::ISecurityAuditLog, m_securityAuditLogCompPtr);
	I_REF(imtauth::ISetupTokenController, m_setupTokenCompPtr);
	I_REF(imtauth::ICredentialController, m_credentialControllerCompPtr);
	I_FACT(imtauth::IUserInfo, m_userFactoryCompPtr);
	I_REF(imtbase::IOperationContextController, m_userOperationContextControllerCompPtr);
	I_REF(imtauth::IUserVerificationCodeSender, m_userVerificationCodeSenderCompPtr);
	I_REF(imtdb::IDatabaseServerConnectionChecker, m_databaseConnectionCheckerCompPtr);
	I_REF(imtauth::IAccountLockoutController, m_accountLockoutControllerCompPtr);
	I_REF(imtauth::IPasswordPolicy, m_passwordPolicyCompPtr);

private:
	imtauthgql::CUserRepresentationController m_userRepresentationController;

	/// The missing superuser was reported (SetupRequired); cleared once a superuser is found
	mutable QAtomicInt m_isSetupRequiredReported;
};


} // namespace imtauthgql


