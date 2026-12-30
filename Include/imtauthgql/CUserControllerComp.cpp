// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CUserControllerComp.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Users.h>
#include <imtauthgql/imtauthgql.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QRegularExpression>
#include <QtCore/QUuid>

// ACF includes
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtauth/CUserVerification.h>
#include <imtauth/CollectionSelection.h>
#include <imtauth/IRole.h>
#include <imtauth/PasswordHashUtils.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauth/UserSessions.h>
#include <imtauth/imtauth.h>
#include <imtauth/PasswordPolicyUtils.h>
#include <imtauth/SecurityAudit.h>
#include <imtservergql/imtservergql.h>


namespace imtauthgql
{


namespace
{


// The permission UserItem requires to read another user
static const QByteArray s_viewUsersPermissionId = QByteArrayLiteral("/Administration/Users/View");


} // anonymous namespace


// reimplemented (icomp::CComponentBase)

void CUserControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_pendingRegistrationsPtr = m_pendingConfirmationStoreCompPtr.IsValid()
				? m_pendingConfirmationStoreCompPtr.GetPtr()
				: &m_localPendingRegistrations;
}


// reimplemented (sdl::V1_0::imtauth::CUsersGqlHandlerCompBase)

sdl::V1_0::imtauth::CChangePasswordPayload CUserControllerComp::OnChangePassword(
			const sdl::V1_0::imtauth::CChangePasswordGqlRequest& changePasswordRequest,
			const imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CChangePasswordPayload payload;
	payload.success = false;

	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' was not set", "CUserControllerComp");
		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password. Error: Component 'UserCollection' was not set"),
					QStringList() << QStringLiteral("InternalError"));
	}

	if (!m_hashCalculatorCompPtr.IsValid() && !m_passwordHasherCompPtr.IsValid()){
		Q_ASSERT_X(false, "Neither 'PasswordHasher' nor 'HashCalculator' was set", "CUserControllerComp");
		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password. Error: No password hashing was set"),
					QStringList() << QStringLiteral("InternalError"));
	}

	sdl::V1_0::imtauth::ChangePasswordRequestArguments arguments = changePasswordRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password. Error: Input argument is invalid"),
					QStringList() << QStringLiteral("InvalidRequest"));
	}

	auto& inputArgument = *arguments.input;
	// The answers name the account only as it was asked for: the login behind an e-mail stays unknown to who does not prove the account
	QByteArray requestedLogin;
	if (inputArgument.login){
		requestedLogin = *inputArgument.login;
	}

	QString oldPassword;
	if (inputArgument.oldPassword){
		oldPassword = *inputArgument.oldPassword;
	}

	QString newPassword;
	if (inputArgument.newPassword){
		newPassword = *inputArgument.newPassword;
	}

	QByteArray verificationCode;
	if (inputArgument.verificationCode){
		verificationCode = inputArgument.verificationCode->toUtf8();
	}

	QByteArray mfaCode;
	if (inputArgument.mfaCode){
		mfaCode = inputArgument.mfaCode->trimmed().toUtf8();
	}

	// An empty password could never sign in, with or without a password policy
	if (newPassword.isEmpty()){
		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password for user '%1'. Error: The new password cannot be empty").arg(QString::fromUtf8(requestedLogin)),
					QStringList() << QStringLiteral("InvalidRequest"));
	}

	bool ok = false;
	bool isAdminRequest = false;

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		const imtauth::IUserInfo* contextUserInfoPtr = gqlContextPtr->GetUserInfo();
		if (contextUserInfoPtr != nullptr){
			const bool isForwarded = !gqlContextPtr->GetServerProductId().isEmpty();
			ok = !isForwarded && contextUserInfoPtr->IsAdmin();
			if (isForwarded && gqlContextPtr->GetPrincipalKind() == imtgql::IGqlContext::PK_USER &&
						gqlContextPtr->GetTenantId().isEmpty() && gqlContextPtr->HasPermissionBoundary()){
				const QByteArray& resetPermission = imtauth::s_resetUserPasswordPermission;
				ok = gqlContextPtr->GetPermissionBoundary().contains(resetPermission) &&
							contextUserInfoPtr->GetLocalPermissions(gqlContextPtr->GetProductId()).contains(resetPermission);
			}
			isAdminRequest = ok;
		}
	}

	QByteArray userId = GetUserIdByLoginOrEmail(requestedLogin);

	imtauth::IUserInfo* userInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userCollectionCompPtr->GetObjectData(userId, dataPtr)){
		userInfoPtr = dynamic_cast<imtauth::IUserInfo*>(dataPtr.GetPtr());
	}

	// An old password is limited like the password of a sign-in, otherwise it could be guessed here past the lockout.
	// An unknown account counts under the entered name, as at the sign-in, so a lock does not tell which accounts exist.
	const bool isOldPasswordChecked = !isAdminRequest && !oldPassword.isEmpty();
	const QByteArray attemptLogin = (userInfoPtr != nullptr) ? userInfoPtr->GetId() : requestedLogin;
	if (isOldPasswordChecked && m_accountLockoutControllerCompPtr.IsValid() && m_accountLockoutControllerCompPtr->IsAccountLocked(attemptLogin)){
		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_passwordVerification,
					imtauth::ISecurityAuditLog::O_FAILURE,
					attemptLogin,
					attemptLogin,
					QStringLiteral("Password change refused, the account is locked"));

		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password for user '%1'. Error: Too many invalid attempts, the account is locked").arg(QString::fromUtf8(requestedLogin)),
					QStringList() << QStringLiteral("AccountLocked"));
	}

	// An unknown account is refused like a wrong password, so the answer does not tell which accounts exist.
	// The credential check of the old password runs as for a known account: a check of an unknown login costs the
	// work of a verification, so the answer time does not tell the account either.
	if (userInfoPtr == nullptr){
		if (!isAdminRequest && m_credentialControllerCompPtr.IsValid()){
			m_credentialControllerCompPtr->CheckCredential(requestedLogin, oldPassword.toUtf8());
		}

		if (isOldPasswordChecked){
			RegisterWrongOldPassword(attemptLogin);
		}

		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password for user '%1'. Error: Invalid login or password.").arg(QString::fromUtf8(requestedLogin)),
					QStringList() << QStringLiteral("InvalidCredentials"));
	}

	// An authenticated user changes only the password of the account that owns the session.
	if (!isAdminRequest && gqlContextPtr != nullptr &&
				gqlContextPtr->GetPrincipalKind() == imtgql::IGqlContext::PK_USER &&
				gqlContextPtr->GetUserId() != userId){
		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password for user '%1'. Error: Invalid login or password.").arg(QString::fromUtf8(requestedLogin)),
					QStringList() << QStringLiteral("InvalidCredentials"));
	}

	// The recovery may name the account by its e-mail; the credentials and the password hash use the login
	const QByteArray login = userInfoPtr->GetId();

	if (!ok && m_credentialControllerCompPtr.IsValid()){
		ok = m_credentialControllerCompPtr->CheckCredential(login, oldPassword.toUtf8());
	}

	// The recovery proves the account by the code sent to its e-mail, not by a pending verification alone
	bool isRecovery = false;
	if (!ok && !verificationCode.isEmpty() && m_userVerificationControllerCompPtr.IsValid()){
		ok = isRecovery = m_userVerificationControllerCompPtr->VerifyUser(userId, verificationCode);
	}

	if (!ok){
		if (isOldPasswordChecked){
			RegisterWrongOldPassword(login);
		}

		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password for user '%1'. Error: Invalid login or password.").arg(QString::fromUtf8(requestedLogin)),
					QStringList() << QStringLiteral("InvalidCredentials"));
	}

	// Told only after the account is proven, so the kind of an account does not show its existence
	imtauth::IUserInfo::SystemInfoList systemInfoList = userInfoPtr->GetSystemInfos();
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : systemInfoList){
		if (systemInfo.enabled && !systemInfo.systemId.isEmpty()){
			return CreateChangePasswordFailure(
						QStringLiteral("Unable to change password for user '%1'. Error: A user from an external system").arg(QString::fromUtf8(requestedLogin)),
						QStringList() << QStringLiteral("ExternalUser"));
		}
	}

	// The e-mail code and an administrator prove the change otherwise; the sign-in asks for the second factor anyway
	bool isSecondFactorNeeded = false;
	if (!isAdminRequest && !isRecovery){
		QString violatedRuleId;
		isSecondFactorNeeded = IsSecondFactorNeeded(userId, mfaCode, gqlRequest, violatedRuleId);
		if (!violatedRuleId.isEmpty()){
			return CreateChangePasswordFailure(
						QStringLiteral("Unable to change password for user '%1'. Error: A code of the second factor is needed (%2)").arg(QString::fromUtf8(requestedLogin), violatedRuleId),
						QStringList() << violatedRuleId);
		}
	}

	if (m_passwordPolicyCompPtr.IsValid()){
		// An expired temporary password opens nothing any more; the e-mail code still proves the account
		int daysUntilExpiration = -1;
		if (!isAdminRequest && !isRecovery
					&& m_passwordPolicyCompPtr->GetPasswordLifetimeStatus(*userInfoPtr, daysUntilExpiration) == imtauth::IPasswordPolicy::LS_TEMPORARY_EXPIRED){
			return CreateChangePasswordFailure(
						QStringLiteral("Unable to change password for user '%1'. Error: The temporary password has expired").arg(QString::fromUtf8(requestedLogin)),
						QStringList() << QStringLiteral("TemporaryPasswordExpired"));
		}

		QStringList violatedRuleIds;
		if (!m_passwordPolicyCompPtr->ValidatePasswordStrength(login, newPassword, violatedRuleIds)){
			return CreateChangePasswordFailure(
						QStringLiteral("Unable to change password for user '%1'. Error: The new password does not fulfill the password policy (%2)")
							.arg(login, violatedRuleIds.join(", ")),
						violatedRuleIds);
		}

		if (!isAdminRequest && !m_passwordPolicyCompPtr->IsPasswordChangeAllowed(*userInfoPtr)){
			return CreateChangePasswordFailure(
						QStringLiteral("Unable to change password for user '%1'. Error: The minimum password age was not reached yet").arg(login),
						QStringList() << QStringLiteral("MinPasswordAge"));
		}

		if (m_passwordPolicyCompPtr->IsPasswordReused(*userInfoPtr, login, newPassword.toUtf8())){
			return CreateChangePasswordFailure(
						QStringLiteral("Unable to change password for user '%1'. Error: The password was already used and may not be reused").arg(login),
						QStringList() << QStringLiteral("PasswordReused"));
		}
	}

	// After the new password was accepted: a code is used up by its check
	if (isSecondFactorNeeded){
		const QString violatedRuleId = VerifySecondFactor(userId, login, mfaCode);
		if (!violatedRuleId.isEmpty()){
			return CreateChangePasswordFailure(
						QStringLiteral("Unable to change password for user '%1'. Error: The code of the second factor was not accepted (%2)").arg(QString::fromUtf8(requestedLogin), violatedRuleId),
						QStringList() << violatedRuleId);
		}
	}

	// Hashed before the code is used up, so a failure leaves the code to repeat the change
	const QByteArray passwordHash = imtauth::CreatePasswordHash(m_passwordHasherCompPtr.GetPtr(), m_hashCalculatorCompPtr.GetPtr(), login, newPassword.toUtf8());
	if (passwordHash.isEmpty()){
		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password for user '%1'. Error: The password could not be hashed").arg(login),
					QStringList() << QStringLiteral("InternalError"));
	}

	// The code is used up before the password changes, so two requests with the same code cannot both change it
	if (isRecovery && !m_userVerificationControllerCompPtr->ConsumeVerification(userId, verificationCode)){
		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password for user '%1'. Error: Invalid login or password.").arg(QString::fromUtf8(requestedLogin)),
					QStringList() << QStringLiteral("InvalidCredentials"));
	}

	// Only a password set for somebody else is temporary
	const imtauth::IUserInfo* actorInfoPtr = (gqlContextPtr != nullptr) ? gqlContextPtr->GetUserInfo() : nullptr;
	if (isAdminRequest && (actorInfoPtr == nullptr || actorInfoPtr->GetId() != login)){
		imtauth::StoreAssignedPasswordHash(*userInfoPtr, passwordHash, m_passwordPolicyCompPtr.GetPtr());
	}
	else{
		imtauth::StoreNewPasswordHash(*userInfoPtr, passwordHash, m_passwordPolicyCompPtr.GetPtr());
	}

	istd::TDelPtr<imtbase::IOperationContext> operationContextPtr =  nullptr;
	if (m_userOperationContextControllerCompPtr.IsValid()){
		operationContextPtr.SetPtr(m_userOperationContextControllerCompPtr->CreateOperationContext("ChangePassword", userId, userInfoPtr));
	}

	if (!m_userCollectionCompPtr->SetObjectData(userId, *userInfoPtr, istd::IChangeable::CM_WITHOUT_REFS, operationContextPtr.GetPtr())){
		return CreateChangePasswordFailure(
					QStringLiteral("Unable to change password for user '%1'. Error: The user could not be stored").arg(login),
					QStringList() << QStringLiteral("StorageError"));
	}

	// A change by the user with his old password, or a reset by an administrator or through the account recovery
	const bool isReset = isAdminRequest || isRecovery;

	// The login of the actor, as in the other events; an anonymous recovery is made by the account itself
	QByteArray actorId = login;
	if (actorInfoPtr != nullptr && !actorInfoPtr->GetId().isEmpty()){
		actorId = actorInfoPtr->GetId();
	}

	// The sessions opened with the old password are closed; the user who changed his own password stays signed in
	if (m_sessionCollectionCompPtr.IsValid()){
		QByteArray keptSessionId;
		imtauth::SessionTokenClaims claims;
		if (!isRecovery && actorInfoPtr != nullptr && actorInfoPtr->GetId() == login && imtauth::ParseSessionTokenClaims(gqlContextPtr->GetToken(), claims)){
			keptSessionId = claims.sessionId;
		}

		if (!imtauth::UserSessions::RemoveUserSessions(*m_sessionCollectionCompPtr, userId, keptSessionId)){
			SendErrorMessage(0, QStringLiteral("The sessions of user '%1' could not be closed after the password change").arg(QString::fromUtf8(login)), "CUserControllerComp");
		}
	}

	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				isReset ? imtauth::SecurityAuditEvents::s_passwordReset : imtauth::SecurityAuditEvents::s_passwordChanged,
				imtauth::ISecurityAuditLog::O_SUCCESS,
				actorId,
				login,
				isRecovery ? QStringLiteral("Account recovery with an e-mail code") : (isAdminRequest ? QStringLiteral("Set by an administrator") : QString()));

	payload.success = true;

	return payload;
}


sdl::V1_0::imtauth::CRegisterUserPayload CUserControllerComp::OnRegisterUser(
			const sdl::V1_0::imtauth::CRegisterUserGqlRequest& registerUserRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CRegisterUserPayload response;
	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' was not set", "CUserControllerComp");
		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	if (!m_userFactoryCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserFactory' was not set", "CUserControllerComp");
		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	if (!m_hashCalculatorCompPtr.IsValid() && !m_passwordHasherCompPtr.IsValid()){
		Q_ASSERT_X(false, "Neither 'PasswordHasher' nor 'HashCalculator' was set", "CUserControllerComp");
		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	sdl::V1_0::imtauth::RegisterUserRequestArguments arguments = registerUserRequest.GetRequestedArguments();
	if (!arguments.input->userData){
		errorMessage = QStringLiteral("Unable to register user. Error: User data is invalid");
		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	QByteArray productId;
	if (arguments.input->productId){
		productId = *arguments.input->productId;
	}

	imtauth::IUserInfoUniquePtr userInfoPtr = m_userFactoryCompPtr.CreateInstance();
	if (!userInfoPtr.IsValid()){
		Q_ASSERT_X(false, "User instance is invalid", "CUserControllerComp");

		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	auto userIdentifierPtr = dynamic_cast<imtbase::IIdentifiable*>(userInfoPtr.GetPtr());
	if (userIdentifierPtr == nullptr){
		Q_ASSERT_X(false, "User instance is invalid", "CUserControllerComp");

		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	sdl::V1_0::imtauth::CUserData userData = *arguments.input->userData;

	// Self-registration cannot grant access: only the superuser may register a user with roles or groups.
	if (!IsSuperuserRequest(gqlRequest)){
		userData.roles = nullptr;
		userData.groups = nullptr;
	}

	QByteArray userId;
	if (arguments.input->userData->id){
		userId = *arguments.input->userData->id;
	}

	if (userId.isEmpty()){
		userId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	}

	userIdentifierPtr->SetObjectUuid(userId);

	// Who registers himself proves his e-mail first: unproven, it could take the address of somebody else
	const bool isConfirmationRequired = !IsSuperuserRequest(gqlRequest)
				&& (m_isRegistrationConfirmationRequiredAttrPtr.IsValid() ? *m_isRegistrationConfirmationRequiredAttrPtr : true);

	// Checked apart from the other fields, so the answer does not tell whether the e-mail has an account
	QString mail;
	if (userData.email){
		mail = *userData.email;
	}
	if (isConfirmationRequired){
		userData.email = nullptr;
	}

	if (!m_userRepresentationController.FillUserInfoFromRepresentation(userData, *userInfoPtr, m_userCollectionCompPtr.GetPtr(), userId, errorMessage)){
		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	// Self-registration never carries an account state: only the superuser may disable an account.
	userInfoPtr->SetEnabled(true);

	imtauth::IUserInfo::SystemInfo systemInfo;
	userInfoPtr->AddToSystem(systemInfo);

	QString password;
	if (userData.password){
		password = *userData.password;
	}

	if (password.isEmpty()){
		errorMessage = QStringLiteral("The password cannot be empty");

		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	if (!userData.username){
		errorMessage = QStringLiteral("The username cannot be empty");

		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	QStringList violatedRuleIds;
	if (!imtauth::CheckNewPassword(m_passwordPolicyCompPtr.GetPtr(), *userInfoPtr, *userData.username, password, violatedRuleIds)){
		QString message = QStringLiteral("The password does not fulfill the password policy (%1)").arg(violatedRuleIds.join(", "));
		SendErrorMessage(0, message, "CUserControllerComp");

		sdl::V1_0::imtauth::CRegisterUserPayload failurePayload;
		failurePayload.id = QByteArray();
		failurePayload.message = message;
		failurePayload.violatedRules.emplace();
		for (const QString& violatedRuleId : violatedRuleIds){
			failurePayload.violatedRules->append(violatedRuleId);
		}

		return failurePayload;
	}

	const QByteArray passwordHash = imtauth::CreatePasswordHash(m_passwordHasherCompPtr.GetPtr(), m_hashCalculatorCompPtr.GetPtr(), *userData.username, password.toUtf8());
	if (passwordHash.isEmpty()){
		errorMessage = QStringLiteral("Unable to register user. Error: The password could not be hashed");
		SendErrorMessage(0, errorMessage, "CUserControllerComp");

		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	imtauth::StoreNewPasswordHash(*userInfoPtr, passwordHash, m_passwordPolicyCompPtr.GetPtr());

	if (isConfirmationRequired){
		userInfoPtr->SetMail(mail);

		imtauth::IUserInfoSharedPtr pendingUserPtr;
		pendingUserPtr.FromUnique(std::move(userInfoPtr));

		return BeginRegistration(pendingUserPtr, productId, errorMessage);
	}

	const QByteArray newUserId = InsertRegisteredUser(*userInfoPtr, userId, productId, gqlRequest, errorMessage);
	if (newUserId.isEmpty()){
		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	response.id = newUserId;

	return response;
}


sdl::V1_0::imtauth::CConfirmRegistrationPayload CUserControllerComp::OnConfirmRegistration(
			const sdl::V1_0::imtauth::CConfirmRegistrationGqlRequest& confirmRegistrationRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CConfirmRegistrationPayload response;
	response.success = false;

	if (!m_userCollectionCompPtr.IsValid() || !m_userVerificationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' or 'UserVerificationController' was not set", "CUserControllerComp");
		response.message = QStringLiteral("Unable to confirm the registration. Error: The server is not configured for it");

		return response;
	}

	sdl::V1_0::imtauth::ConfirmRegistrationRequestArguments arguments = confirmRegistrationRequest.GetRequestedArguments();
	QByteArray registrationId;
	QByteArray code;
	if (arguments.input.has_value()){
		if (arguments.input->registrationId){
			registrationId = *arguments.input->registrationId;
		}
		if (arguments.input->code){
			code = arguments.input->code->toUtf8();
		}
	}

	const QString invalidCodeMessage = QStringLiteral("The code is wrong or expired. Check it or send a new code.");

	QVariant pendingValue;
	if (registrationId.isEmpty() || !m_pendingRegistrationsPtr->Find(registrationId, pendingValue)){
		response.message = invalidCodeMessage;

		return response;
	}

	PendingRegistration pending = pendingValue.value<PendingRegistration>();

	// The code of an e-mail in use was never sent: it is checked like any other, so the answer is the same
	if (pending.isDecoy){
		m_userVerificationControllerCompPtr->VerifyUser(pending.verificationId, code);
		response.message = invalidCodeMessage;

		return response;
	}

	if (!m_userVerificationControllerCompPtr->ConsumeVerification(pending.verificationId, code)){
		response.message = invalidCodeMessage;

		return response;
	}

	m_pendingRegistrationsPtr->Remove(registrationId);

	imtauth::IUserInfo* userInfoPtr = pending.userPtr.GetPtr();
	imtbase::IIdentifiable* identifiablePtr = dynamic_cast<imtbase::IIdentifiable*>(userInfoPtr);
	if (userInfoPtr == nullptr || identifiablePtr == nullptr){
		response.message = QStringLiteral("Unable to confirm the registration. Error: The account is invalid");

		return response;
	}

	// Somebody may have taken the login or the e-mail while the code was on its way
	QString errorMessage;
	if (!imtauth::UserIdentifiers::IsLoginAvailable(*m_userCollectionCompPtr, userInfoPtr->GetId(), identifiablePtr->GetObjectUuid(), errorMessage)
				|| !imtauth::UserIdentifiers::IsMailAvailable(*m_userCollectionCompPtr, userInfoPtr->GetMail(), identifiablePtr->GetObjectUuid(), errorMessage)){
		response.message = errorMessage;

		return response;
	}

	const QByteArray userId = InsertRegisteredUser(*userInfoPtr, identifiablePtr->GetObjectUuid(), pending.productId, gqlRequest, errorMessage);
	if (userId.isEmpty()){
		response.message = errorMessage;

		return response;
	}

	response.id = userId;
	response.success = true;

	return response;
}


sdl::V1_0::imtauth::CCheckEmailPayload CUserControllerComp::OnCheckEmail(
			const sdl::V1_0::imtauth::CCheckEmailGqlRequest& checkEmailRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCheckEmailPayload retVal;

	sdl::V1_0::imtauth::CCheckEmailPayload& response = retVal;
	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' was not set", "CUserControllerComp");

		return sdl::V1_0::imtauth::CCheckEmailPayload();
	}

	if (!m_userVerificationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserVerificationController' was not set", "CUserControllerComp");

		return sdl::V1_0::imtauth::CCheckEmailPayload();
	}

	response.success = false;

	sdl::V1_0::imtauth::CheckEmailRequestArguments arguments = checkEmailRequest.GetRequestedArguments();
	
	QString email;
	if (arguments.input->email){
		email = *arguments.input->email;
	}

	if (email.isEmpty()){
		response.message = QStringLiteral("Unable to check email. Error: email is empty");

		return retVal;
	}

	// Anyone may ask, so the answer neither names the account nor tells whether one exists
	response.success = true;

	return retVal;
}


sdl::V1_0::imtauth::CSendEmailCodePayload CUserControllerComp::OnSendEmailCode(
			const sdl::V1_0::imtauth::CSendEmailCodeGqlRequest& sendEmailCodeRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CSendEmailCodePayload retVal;
	sdl::V1_0::imtauth::CSendEmailCodePayload& response = retVal;

	if (!m_userVerificationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserVerificationController' was not set", "CUserControllerComp");
		return retVal;
	}

	sdl::V1_0::imtauth::SendEmailCodeRequestArguments arguments = sendEmailCodeRequest.GetRequestedArguments();
	QByteArray login;
	if (arguments.input->login){
		login = *arguments.input->login;
	}

	response.login = login;
	response.success = false;

	const QByteArray objectId = GetUserIdByLoginOrEmail(login);
	imtauth::IUserInfoSharedPtr userInfoPtr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!objectId.isEmpty() && m_userCollectionCompPtr.IsValid() && m_userCollectionCompPtr->GetObjectData(objectId, dataPtr) && dataPtr.IsValid()){
		userInfoPtr.SetCastedPtr<istd::IChangeable>(dataPtr);
	}

	// Unknown accounts and failed sendings get the same answer, so it tells no account exists; the failure is logged
	if (userInfoPtr.IsValid()){
		SendUserCode(objectId, *userInfoPtr.GetPtr());
	}

	response.success = true;

	return retVal;
}


sdl::V1_0::imtauth::CCheckEmailCodePayload CUserControllerComp::OnCheckEmailCode(
			const sdl::V1_0::imtauth::CCheckEmailCodeGqlRequest& checkEmailCodeRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCheckEmailCodePayload response;

	if (!m_userVerificationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserVerificationController' was not set", "CUserControllerComp");

		return sdl::V1_0::imtauth::CCheckEmailCodePayload();
	}

	sdl::V1_0::imtauth::CheckEmailCodeRequestArguments arguments = checkEmailCodeRequest.GetRequestedArguments();
	
	QByteArray login;
	if (arguments.input->login){
		login = *arguments.input->login;
	}

	QByteArray userId = GetUserIdByLoginOrEmail(login);

	QString code;
	if (arguments.input->code){
		code = *arguments.input->code;
	}

	response.correctCode = m_userVerificationControllerCompPtr->VerifyUser(userId, code.toUtf8());

	return response;
}


sdl::V1_0::imtauth::CCheckSuperuserPayload CUserControllerComp::OnCheckSuperuserExists(
			const sdl::V1_0::imtauth::CCheckSuperuserExistsGqlRequest& /*checkSuperuserExistsRequest*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCheckSuperuserPayload retVal;
	sdl::V1_0::imtauth::CCheckSuperuserPayload& response = retVal;

	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' was not set", "CUserControllerComp");

		return retVal;
	}

	response.message = "";

	if (m_databaseConnectionCheckerCompPtr.IsValid()){
		QString connectionMessage;
		if (m_databaseConnectionCheckerCompPtr->CheckDatabaseConnection(connectionMessage) == imtdb::IDatabaseServerConnectionChecker::DS_NOT_CONNECTED){
			response.status = sdl::V1_0::imtauth::ExistsStatus::UNKNOWN;
			response.message = connectionMessage;

			return retVal;
		}
	}

	imtauth::IUserInfoSharedPtr userInfoPtr = GetUserInfoByLogin(imtauth::s_superuserLogin);
	if (!userInfoPtr.IsValid()){
		response.status = sdl::V1_0::imtauth::ExistsStatus::NOT_EXISTS;

		// The client asks for the token only where the server requires one; it is issued now if there is none yet
		if (m_setupTokenCompPtr.IsValid()){
			if (!m_setupTokenCompPtr->EnsureSetupToken()){
				response.status = sdl::V1_0::imtauth::ExistsStatus::UNKNOWN;
				response.message = QStringLiteral("The setup token cannot be issued. See the log of the server");

				return retVal;
			}

			response.setupTokenRequired = true;
		}

		// Until the superuser exists, whoever reaches the server first can create it: reported once, not at every check
		if (m_isSetupRequiredReported.testAndSetOrdered(0, 1)){
			imtauth::ReportSecurityEvent(
						m_securityAuditLogCompPtr.GetPtr(),
						imtauth::SecurityAuditEvents::s_setupRequired,
						imtauth::ISecurityAuditLog::O_SUCCESS,
						QByteArray(),
						imtauth::s_superuserLogin,
						QStringLiteral("No superuser exists"),
						QByteArray(),
						imtauth::ISecurityAuditLog::S_WARNING);
		}

		return retVal;
	}

	m_isSetupRequiredReported.storeRelease(0);

	response.status = sdl::V1_0::imtauth::ExistsStatus::EXISTS;

	return retVal;
}


sdl::V1_0::imtauth::CCreateSuperuserPayload CUserControllerComp::OnCreateSuperuser(
			const sdl::V1_0::imtauth::CCreateSuperuserGqlRequest& createSuperuserRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CCreateSuperuserPayload retVal;
	sdl::V1_0::imtauth::CCreateSuperuserPayload& response = retVal;

	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserCollection' was not set", "CUserControllerComp");

		return retVal;
	}

	if (!m_hashCalculatorCompPtr.IsValid() && !m_passwordHasherCompPtr.IsValid()){
		Q_ASSERT_X(false, "Neither 'PasswordHasher' nor 'HashCalculator' was set", "CUserControllerComp");

		return retVal;
	}

	response.success = false;
	response.message = "";

	// A refused attempt names the reason, never the password or the e-mail; nobody is signed in at setup
	auto reportFailure = [this](const QString& reason){
		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_superuserSetup,
					imtauth::ISecurityAuditLog::O_FAILURE,
					QByteArray(),
					imtauth::s_superuserLogin,
					reason);
	};

	bool isRead = true;
	const QByteArrayList userIds = imtauth::UserIdentifiers::FindUsersByLogin(*m_userCollectionCompPtr, imtauth::s_superuserLogin, &isRead);
	if (!isRead || !userIds.isEmpty()){
		response.message = isRead ? QStringLiteral("Superuser already exists") : QStringLiteral("The users cannot be read to check the login");
		reportFailure(*response.message);

		return retVal;
	}

	sdl::V1_0::imtauth::CreateSuperuserRequestArguments arguments = createSuperuserRequest.GetRequestedArguments();
	if (!arguments.input.has_value()){
		response.message = QStringLiteral("The input is required");
		reportFailure(*response.message);

		return retVal;
	}

	// Checked before the input, so that nobody without the token learns anything about the password policy
	if (m_setupTokenCompPtr.IsValid()){
		const QByteArray setupToken = arguments.input->setupToken.has_value() ? arguments.input->setupToken->toUtf8() : QByteArray();
		if (!m_setupTokenCompPtr->EnsureSetupToken()){
			response.message = QStringLiteral("The setup token cannot be issued. See the log of the server");
			reportFailure(QStringLiteral("No setup token could be issued"));

			return retVal;
		}

		if (!m_setupTokenCompPtr->CheckSetupToken(setupToken)){
			response.message = QStringLiteral("The setup token is missing or wrong. It is in the file named in the log of the server");
			reportFailure(setupToken.isEmpty() ? QStringLiteral("Missing setup token") : QStringLiteral("Wrong setup token"));

			return retVal;
		}
	}

	QString name;
	if (arguments.input->name){
		name = *arguments.input->name;
	}

	if (name.isEmpty()){
		name = "superuser";
	}

	QString mail;
	if (arguments.input->mail){
		mail = *arguments.input->mail;
	}

	if (mail.isEmpty()){
		response.message = QStringLiteral("Unable to create superuser with empty email");
		reportFailure(QStringLiteral("Empty e-mail"));
		return retVal;
	}

	QString password;
	if (arguments.input->password){
		password = *arguments.input->password;
	}

	if (password.isEmpty()){
		response.message = QStringLiteral("Unable to create superuser with empty password");
		reportFailure(QStringLiteral("Empty password"));
		return retVal;
	}

	imtauth::IUserInfoUniquePtr superuserInfoPtr = m_userFactoryCompPtr.CreateInstance();
	if (!superuserInfoPtr.IsValid()){
		Q_ASSERT_X(false, "User instance is invalid", "CUserControllerComp");
		return retVal;
	}
	
	if (!superuserInfoPtr.IsValid()){
		Q_ASSERT_X(false, "User instance is invalid", "CUserControllerComp");
		return retVal;
	}

	auto userIdentifierPtr = dynamic_cast<imtbase::IIdentifiable*>(superuserInfoPtr.GetPtr());
	if (userIdentifierPtr == nullptr){
		Q_ASSERT_X(false, "User instance is invalid", "CUserControllerComp");

		return retVal;
	}

	QByteArray objectId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	QByteArray login = imtauth::s_superuserLogin;

	QStringList violatedRuleIds;
	if (!imtauth::CheckNewPassword(m_passwordPolicyCompPtr.GetPtr(), *superuserInfoPtr, login, password, violatedRuleIds)){
		response.message = QStringLiteral("Unable to create superuser. Error: The password does not fulfill the password policy (%1)").arg(violatedRuleIds.join(", "));
		reportFailure(QStringLiteral("Password policy not fulfilled (%1)").arg(violatedRuleIds.join(", ")));
		return retVal;
	}

	const QByteArray passwordHash = imtauth::CreatePasswordHash(m_passwordHasherCompPtr.GetPtr(), m_hashCalculatorCompPtr.GetPtr(), login, password.toUtf8());
	if (passwordHash.isEmpty()){
		response.message = QStringLiteral("Unable to create superuser. Error: The password could not be hashed");
		reportFailure(QStringLiteral("The password could not be hashed"));
		return retVal;
	}

	// An e-mail names one account, so it can sign in and recover the password
	QString mailError;
	if (!imtauth::UserIdentifiers::IsMailAvailable(*m_userCollectionCompPtr, mail, objectId, mailError)){
		response.message = QStringLiteral("Unable to create superuser. Error: %1").arg(mailError);
		reportFailure(QStringLiteral("E-mail not available"));
		return retVal;
	}

	userIdentifierPtr->SetObjectUuid(objectId);
	superuserInfoPtr->SetId(login);
	superuserInfoPtr->SetName(name);
	superuserInfoPtr->SetMail(mail);
	imtauth::StoreNewPasswordHash(*superuserInfoPtr, passwordHash, m_passwordPolicyCompPtr.GetPtr());

	imtauth::IUserInfo::SystemInfo systemInfo;
	superuserInfoPtr->AddToSystem(systemInfo);

	QByteArray result = m_userCollectionCompPtr->InsertNewObject("User", "superuser", "System administrator", superuserInfoPtr.GetPtr(), objectId);
	if (result.isEmpty()){
		response.message = QStringLiteral("Unable to insert superuser to user collection");
		reportFailure(*response.message);
		return retVal;
	}

	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_userCreated,
				imtauth::ISecurityAuditLog::O_SUCCESS,
				QByteArray(),
				login,
				QStringLiteral("Superuser created at setup"));

	// Used once: a superuser that is removed later needs a new token
	if (m_setupTokenCompPtr.IsValid()){
		m_setupTokenCompPtr->RemoveSetupToken();
	}

	response.success = true;

	return retVal;
}


sdl::V1_0::imtauth::CUserObjectId CUserControllerComp::OnGetUserObjectId(
			const sdl::V1_0::imtauth::CGetUserObjectIdGqlRequest& getUserObjectIdRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CUserObjectId response;

	sdl::V1_0::imtauth::GetUserObjectIdRequestArguments arguments = getUserObjectIdRequest.GetRequestedArguments();
	if (!arguments.input.HasValue()){
		errorMessage = QStringLiteral("Unable to get user object-ID. Error: GraphQL version is invalid");
		return response;
	}

	if (!arguments.input->login.HasValue()){
		errorMessage = QStringLiteral("Unable to get user object-ID. Error: Login field is invalid");
		return response;
	}

	QByteArray login = *arguments.input->login;
	QByteArray objectId = GetUserIdByLogin(login);

	// The id of another account is told to whoever may view users, like UserItem
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const QByteArray requestUserId = gqlContextPtr != nullptr ? gqlContextPtr->GetUserId() : QByteArray();
	const bool isOwnAccount = !requestUserId.isEmpty() && requestUserId == objectId;
	const bool mayViewUsers = gqlContextPtr != nullptr && imtauth::HasPermission(imtservergql::GetUserPermissions(*gqlContextPtr), s_viewUsersPermissionId);
	if (!isOwnAccount && !mayViewUsers && !IsSuperuserRequest(gqlRequest)){
		errorMessage = QStringLiteral("Unable to get user object-ID. Error: No permission to view other users");
		SendWarningMessage(0, errorMessage, "CUserControllerComp");
		return response;
	}

	response.objectId = objectId;

	return response;
}


sdl::V1_0::imtauth::CUnlockUserPayload CUserControllerComp::OnUnlockUser(
			const sdl::V1_0::imtauth::CUnlockUserGqlRequest& unlockUserRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CUnlockUserPayload response;
	response.success = false;

	if (!IsSuperuserRequest(gqlRequest)){
		errorMessage = QStringLiteral("Unable to unlock user account. Error: Only the superuser can unlock an account");
		SendWarningMessage(0, errorMessage, "CUserControllerComp");
		return response;
	}

	if (!m_accountLockoutControllerCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to unlock user account. Error: Component 'AccountLockoutController' was not set");
		SendErrorMessage(0, errorMessage, "CUserControllerComp");

		return response;
	}

	sdl::V1_0::imtauth::UnlockUserRequestArguments arguments = unlockUserRequest.GetRequestedArguments();
	if (!arguments.input.HasValue()){
		errorMessage = QStringLiteral("Unable to unlock user account. Error: Input argument is invalid");
		return response;
	}

	if (!arguments.input->login.HasValue()){
		errorMessage = QStringLiteral("Unable to unlock user account. Error: Login field is invalid");
		return response;
	}

	QByteArray login = *arguments.input->login;

	m_accountLockoutControllerCompPtr->UnlockAccount(login);

	response.success = true;
	response.message = QStringLiteral("Account '%1' has been unlocked").arg(QString(login));

	return response;
}


sdl::V1_0::imtauth::CPasswordPolicyPayload CUserControllerComp::OnGetPasswordPolicy(
			const sdl::V1_0::imtauth::CGetPasswordPolicyGqlRequest& /*getPasswordPolicyRequest*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CPasswordPolicyPayload response;

	// Without a policy component all rules stay neutral, which is what the server enforces too.
	imtauth::IPasswordPolicy::StrengthRules rules;
	int historyDepth = 0;
	if (m_passwordPolicyCompPtr.IsValid()){
		rules = m_passwordPolicyCompPtr->GetStrengthRules();
		historyDepth = m_passwordPolicyCompPtr->GetPasswordHistoryDepth();
	}

	response.minLength = rules.minLength;
	response.maxLength = rules.maxLength;
	response.requireLowercase = rules.requireLowercase;
	response.requireUppercase = rules.requireUppercase;
	response.requireDigit = rules.requireDigit;
	response.requireSpecialChar = rules.requireSpecialChar;
	response.rejectLoginAsPassword = rules.rejectLoginAsPassword;
	response.blocklistUsed = rules.blocklistUsed;
	response.historyDepth = historyDepth;
	response.assignedPasswordTemporary = m_passwordPolicyCompPtr.IsValid() && m_passwordPolicyCompPtr->IsAssignedPasswordTemporary();
	response.temporaryPasswordLifetime = m_passwordPolicyCompPtr.IsValid() ? m_passwordPolicyCompPtr->GetTemporaryPasswordLifetime() : 0;

	return response;
}


// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)

bool CUserControllerComp::CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	QByteArray commandId = gqlRequest.GetCommandId();
	if (commandId == sdl::V1_0::imtauth::CCheckSuperuserExistsGqlRequest::GetCommandId() ||
		commandId == sdl::V1_0::imtauth::CCreateSuperuserGqlRequest::GetCommandId() ||
		commandId == sdl::V1_0::imtauth::CGetPasswordPolicyGqlRequest::GetCommandId() ||
		commandId == sdl::V1_0::imtauth::CRegisterUserGqlRequest::GetCommandId() ||
		commandId == sdl::V1_0::imtauth::CConfirmRegistrationGqlRequest::GetCommandId()){
		return true;
	}

	return BaseClass::CheckPermissions(gqlRequest, errorMessage);
}


// private methods

void CUserControllerComp::RegisterWrongOldPassword(const QByteArray& login) const
{
	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_passwordVerification,
				imtauth::ISecurityAuditLog::O_FAILURE,
				login,
				login,
				QStringLiteral("Invalid old password at a password change"));

	// A right old password does not reset the counter: the second factor may not have been checked yet
	if (m_accountLockoutControllerCompPtr.IsValid()){
		m_accountLockoutControllerCompPtr->RegisterFailedAttempt(login);
	}
}


bool CUserControllerComp::IsSecondFactorNeeded(
			const QByteArray& userId,
			const QByteArray& mfaCode,
			const imtgql::CGqlRequest& gqlRequest,
			QString& violatedRuleId) const
{
	if (!m_mfaManagerCompPtr.IsValid()){
		return false;
	}

	// The session was opened with the second factor. A personal access token was not, it is no session
	if (IsSessionTokenRequest(gqlRequest) && gqlRequest.GetRequestContext()->GetUserId() == userId){
		return false;
	}

	bool isRead = true;
	const bool isEnrolled = m_mfaManagerCompPtr->IsEnrolled(userId, &isRead);
	if (!isRead){
		// Unknown is not "not set up"
		violatedRuleId = QStringLiteral("SecondFactorUnavailable");

		return true;
	}

	if (isEnrolled && mfaCode.isEmpty()){
		violatedRuleId = QStringLiteral("SecondFactorRequired");
	}

	return isEnrolled;
}


QString CUserControllerComp::VerifySecondFactor(const QByteArray& userId, const QByteArray& login, const QByteArray& mfaCode) const
{
	const imtauth::IMfaManager::VerificationResult result = m_mfaManagerCompPtr->VerifyCode(userId, mfaCode);
	switch (result){
	case imtauth::IMfaManager::VR_ACCEPTED:
		return QString();

	case imtauth::IMfaManager::VR_RECOVERY_CODE_ACCEPTED:
		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_secondFactorVerification,
					imtauth::ISecurityAuditLog::O_SUCCESS,
					login,
					login,
					QStringLiteral("Recovery code used at a password change"));
		return QString();

	case imtauth::IMfaManager::VR_UNAVAILABLE:
		return QStringLiteral("SecondFactorUnavailable");

	default:
		break;
	}

	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_secondFactorVerification,
				imtauth::ISecurityAuditLog::O_FAILURE,
				login,
				login,
				QStringLiteral("Wrong or used code of the second factor at a password change"));
	if (m_accountLockoutControllerCompPtr.IsValid()){
		m_accountLockoutControllerCompPtr->RegisterFailedAttempt(login);
	}

	return QStringLiteral("SecondFactorInvalid");
}


sdl::V1_0::imtauth::CChangePasswordPayload CUserControllerComp::CreateChangePasswordFailure(
			const QString& message,
			const QStringList& violatedRuleIds) const
{
	SendErrorMessage(0, message, "CUserControllerComp");

	// The message is carried in the payload instead of the GQL error channel:
	// a non-empty errorMessage makes the generated handler drop the payload.
	sdl::V1_0::imtauth::CChangePasswordPayload payload;
	payload.success = false;
	payload.message = message;

	payload.violatedRules.emplace();
	for (const QString& violatedRuleId : violatedRuleIds){
		payload.violatedRules->append(violatedRuleId);
	}

	return payload;
}


bool CUserControllerComp::SendUserCode(const QByteArray& userId, const imtauth::IUserInfo& userInfo) const
{
	if (!m_userVerificationControllerCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserVerificationController' was not set", "CUserControllerComp");
		return false;
	}

	if (!m_userVerificationCodeSenderCompPtr.IsValid()){
		Q_ASSERT_X(false, "Attribute 'UserVerificationCodeSender' was not set", "CUserControllerComp");
		return false;
	}

	imtauth::CUserVerification userVerification;
	bool ok = m_userVerificationControllerCompPtr->GenerateVerificationData(userId, &userVerification);
	if (ok){
		if (!m_userVerificationCodeSenderCompPtr->SendCode(userInfo, userVerification.GetVerificationCode())){
			SendErrorMessage(0,
							QStringLiteral("Unable to send verification code to '%1' for user '%2'. Error: Unknown error")
								.arg(userInfo.GetMail(), userInfo.GetName()),
							"CUserControllerComp");

			return false;
		}
	}
	else{
		SendWarningMessage(0,
						QStringLiteral("No verification code for user '%1': the limit of codes or wrong codes is reached, or the code could not be stored")
							.arg(QString::fromUtf8(userInfo.GetId())),
						"CUserControllerComp");
	}

	return ok;
}


QByteArray CUserControllerComp::InsertRegisteredUser(
			imtauth::IUserInfo& userInfo,
			const QByteArray& userId,
			const QByteArray& productId,
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (m_roleCollectionCompPtr.IsValid()){
		// The roles of the product are the candidates for its default role
		const imtbase::IObjectCollection::Ids roleIds = imtauth::CollectionSelection::SelectIds(
					*m_roleCollectionCompPtr, imtauth::CollectionSelection::ColumnEquals("ProductId", productId), {"ProductId"});
		for (const QByteArray& roleId : roleIds){
			imtbase::IObjectCollection::DataPtr roleDataPtr;
			if (m_roleCollectionCompPtr->GetObjectData(roleId, roleDataPtr)){
				auto roleInfoPtr = dynamic_cast<const imtauth::IRole*>(roleDataPtr.GetPtr());
				if (roleInfoPtr != nullptr){
					if (roleInfoPtr->GetProductId() == productId && roleInfoPtr->IsDefault()){
						userInfo.AddRole(productId, roleId);
						break;
					}
				}
			}
		}
	}

	const QByteArray objectId = m_userCollectionCompPtr->InsertNewObject("User", userInfo.GetName(), "", &userInfo, userId);
	if (objectId.isEmpty()){
		errorMessage = QStringLiteral("The account could not be created. Please try again later");
		SendWarningMessage(0, QStringLiteral("Unable to register user. Error: Insert object to collection failed"), "CUserControllerComp");

		return QByteArray();
	}

	// A signed-in caller creates the account for someone else; without one it is a self-registration
	QByteArray actorId = userInfo.GetId();
	QString details = QStringLiteral("Self-registration");
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* actorInfoPtr = (gqlContextPtr != nullptr) ? gqlContextPtr->GetUserInfo() : nullptr;
	if (actorInfoPtr != nullptr && !actorInfoPtr->GetId().isEmpty()){
		actorId = actorInfoPtr->GetId();
		details = IsSuperuserRequest(gqlRequest) ? QStringLiteral("Created by an administrator") : QStringLiteral("Created by a signed-in user");
	}

	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_userCreated,
				imtauth::ISecurityAuditLog::O_SUCCESS,
				actorId,
				userInfo.GetId(),
				details,
				productId);

	return userId;
}


sdl::V1_0::imtauth::CRegisterUserPayload CUserControllerComp::BeginRegistration(
			imtauth::IUserInfoSharedPtr userInfoPtr,
			const QByteArray& productId,
			QString& errorMessage) const
{
	const QString mail = userInfoPtr->GetMail();
	const QString mailKey = imtauth::UserIdentifiers::CreateMailKey(mail);
	if (mailKey.isEmpty() || !mail.contains('@') || mail.contains(QRegularExpression(QStringLiteral("\\s")))){
		errorMessage = QStringLiteral("Please enter a valid e-mail address. It is needed to confirm the account");

		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	if (!m_userVerificationControllerCompPtr.IsValid() || !m_registrationCodeSenderCompPtr.IsValid()){
		errorMessage = QStringLiteral("This server cannot send confirmation e-mails, so new accounts cannot be registered. Please contact the administrator");
		SendErrorMessage(0, QStringLiteral("Self-registration needs 'UserVerificationController' and 'RegistrationCodeSender'"), "CUserControllerComp");

		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	// An e-mail in use gets the same answer; its owner is told about the attempt, nobody gets a code
	QString availabilityMessage;
	const bool isDecoy = !imtauth::UserIdentifiers::IsMailAvailable(*m_userCollectionCompPtr, mail, QByteArray(), availabilityMessage);

	// One code per e-mail at a time: a new registration with the same e-mail replaces the previous one
	PendingRegistration pending;
	pending.userPtr = userInfoPtr;
	pending.productId = productId;
	pending.verificationId = QByteArrayLiteral("Registration:") + mailKey.toUtf8();
	pending.isDecoy = isDecoy;
	pending.expiresAtMs = QDateTime::currentMSecsSinceEpoch() + 30 * 60 * 1000;

	// The limits of the codes count every attempt, with a code sent or not
	imtauth::CUserVerification verification;
	const bool isCodeIssued = m_userVerificationControllerCompPtr->GenerateVerificationData(pending.verificationId, &verification);

	const QByteArray registrationId = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	if (isCodeIssued){
		m_pendingRegistrationsPtr->Put(registrationId, pending.verificationId, QVariant::fromValue(pending), pending.expiresAtMs);
	}
	else{
		m_pendingRegistrationsPtr->RemoveGroup(pending.verificationId);
	}

	if (!isCodeIssued){
		SendWarningMessage(0, QStringLiteral("No registration code for an e-mail: the limit of codes is reached, or the code could not be stored"), "CUserControllerComp");
	}
	else if (isDecoy){
		if (m_registrationNoticeSenderCompPtr.IsValid() && !m_registrationNoticeSenderCompPtr->SendCode(*userInfoPtr, QByteArray())){
			SendErrorMessage(0, QStringLiteral("The notice about a registration with an e-mail in use could not be sent"), "CUserControllerComp");
		}
	}
	else if (!m_registrationCodeSenderCompPtr->SendCode(*userInfoPtr, verification.GetVerificationCode())){
		errorMessage = QStringLiteral("The confirmation code could not be sent. Check the e-mail address or try again later");
		SendErrorMessage(0, errorMessage, "CUserControllerComp");

		return sdl::V1_0::imtauth::CRegisterUserPayload();
	}

	// The same answer in every case: it tells nothing about the e-mail
	sdl::V1_0::imtauth::CRegisterUserPayload response;
	response.id = QByteArray();
	response.registrationId = registrationId;

	return response;
}


imtauth::IUserInfoSharedPtr CUserControllerComp::GetUserInfoByLogin(const QByteArray& login) const
{
	QByteArray userObjectId = GetUserIdByLogin(login);
	if (userObjectId.isEmpty()){
		return nullptr;
	}

	imtauth::IUserInfoSharedPtr userInfoPtr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userCollectionCompPtr->GetObjectData(userObjectId, dataPtr)){
		if (dataPtr.IsValid()){
			userInfoPtr.SetCastedPtr<istd::IChangeable>(dataPtr);
		}
	}

	return userInfoPtr;
}


QByteArray CUserControllerComp::GetUserIdByLogin(const QByteArray& login) const
{
	imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
	fieldFilter.fieldId = "Id";
	fieldFilter.filterValue = login;
	
	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.AddFieldFilter(fieldFilter);
	
	iprm::CParamsSet filterParam;
	filterParam.SetEditableParameter("ComplexFilter", &complexFilter);

	imtbase::IObjectCollection::Ids userIds = m_userCollectionCompPtr->GetElementIds(0, -1, &filterParam);
	if (!userIds.isEmpty()){
		return userIds[0];
	}

	return QByteArray();
}


QByteArray CUserControllerComp::GetUserIdByLoginOrEmail(const QByteArray& loginOrEmail) const
{
	if (!m_userCollectionCompPtr.IsValid()){
		return QByteArray();
	}

	// The same account as a sign-in with this name: an e-mail of several accounts names none
	bool isRead = true;
	const QByteArray retVal = imtauth::UserIdentifiers::FindUserBySignInName(*m_userCollectionCompPtr, loginOrEmail, &isRead);
	if (!isRead){
		SendErrorMessage(0, QStringLiteral("The users cannot be read to find an account"), "CUserControllerComp");
	}

	return retVal;
}


} // namespace imtauthgql
