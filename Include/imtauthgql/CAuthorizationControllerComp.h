// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/istd.h>
#include <istd/TNullableValue.h>

// ImtCore includes
#include <istd/istd.h>
#include <istd/TNullableValue.h>
#include <imtbase/IObjectCollection.h>
#include <imtcrypt/IHashGenerator.h>
#include <imtauth/ICredentialController.h>
#include <imtauth/IAccountLockoutController.h>
#include <imtauth/ISecurityAuditLog.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/IJwtSessionController.h>
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtauthgql/ISpaceAccessProvider.h>
#include <imtauthgql/CAuthorizationControllerCompBase.h>


namespace imtauthgql
{


class CAuthorizationControllerComp:
			public CAuthorizationControllerCompBase,
			virtual public ISpaceAccessProvider
{
public:
	typedef CAuthorizationControllerCompBase BaseClass;

	I_BEGIN_COMPONENT(CAuthorizationControllerComp);
		I_REGISTER_INTERFACE(ISpaceAccessProvider);
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "User collection", true, "UserCollection");
		I_ASSIGN(m_userConnectionCollectionCompPtr, "UserConnectionCollection", "User connection collection", false, "UserConnectionCollection");
		I_ASSIGN_MULTI_0(m_credentialControllersCompPtr, "CredentialControllers", "Credential Controllers", true);
		I_ASSIGN(m_accountLockoutControllerCompPtr, "AccountLockoutController", "Account lockout controller limiting consecutive invalid access attempts", false, "AccountLockoutController");
		I_ASSIGN(m_securityAuditLogCompPtr, "SecurityAuditLog", "Security audit trail: sign-ins, refused sign-ins, sign-outs", false, "SecurityAuditLog");
		I_ASSIGN_MULTI_0(m_systemIdsAttrPtr, "SystemIds", "System-IDs", true);
		I_ASSIGN(m_jwtSessionControllerCompPtr, "JwtSessionController", "JWT session controller", false, "JwtSessionController");
		I_ASSIGN(m_personalAccessTokenManagerCompPtr, "PersonalAccessTokenManager", "Personal access token manager", false, "PersonalAccessTokenManager");
		I_ASSIGN(m_patPrefixAttrPtr, "PatPrefix", "Personal access token prefix", false, "imt_pat_");
	I_END_COMPONENT;

	// reimplemented (imtauthgql::ISpaceAccessProvider)
	virtual bool GetSpaceAccess(
				const imtgql::CGqlRequest& gqlRequest,
				const QByteArray& tenantId,
				imtbase::TenantType tenantType,
				SpaceAccess& access) const override;

protected:
	/**
		False if the system use notification must be accepted and \a accepted is not true; \a errorMessage is then set
		in the language \a languageId. Checked before the credentials, so a refused sign-in is no failed attempt.
	*/
	bool IsSystemUseNotificationAccepted(const istd::TNullableValue<bool>& accepted, const QByteArray& languageId, QString& errorMessage) const;
	/**
		Text of the system use notification without the surrounding white space; empty: no notification.
	*/
	QString GetSystemUseNotificationText() const;
	/**
		True if a sign-in needs the acceptance of the system use notification: there is a text and its acceptance is enabled.
	*/
	bool IsSystemUseNotificationAcknowledgmentRequired() const;
	QByteArray GetUserObjectId(const QByteArray& login) const;
	bool CheckCredential(const QByteArray& systemId, const QByteArray& login, const QByteArray& password) const;
	/**
		Permissions of the product the user holds in the personal space: those of the roles bound to no organization, as the server checks a request there.
	*/
	QByteArrayList CalculateGlobalPermissions(const imtauth::IUserInfo& userInfo, const QByteArray& userId, const QByteArray& productId) const;
	/**
		Permissions of the product the user holds in the organization: its roles there within the permission scope of the organization,
		the whole scope for an owner who holds it.
		\param delegatedAccessPtr	Permissions given by the contracts of the organizations; none without it.
	*/
	QByteArrayList CalculateTenantPermissions(
				const QByteArray& userId,
				const imtauth::IUserInfo& userInfo,
				const QByteArray& tenantId,
				const QByteArray& productId,
				const QByteArrayList& tenantPermissions,
				bool holdsWholeScope,
				const imtauth::IDelegatedAccess* delegatedAccessPtr) const;
	/**
		Response for invalid credentials, in the language \a languageId.
		With a positive \a remainingAttempts the message warns how many attempts are left before the lock of \a lockoutDurationSecs.
	*/
	sdl::V1_0::imtauth::CAuthorizationPayload CreateInvalidLoginOrPasswordResponse(
				const QByteArray& login,
				QString& errorMessage,
				const QByteArray& languageId = QByteArray(),
				int remainingAttempts = -1,
				qint64 lockoutDurationSecs = -1) const;
	/**
		Response for an account that is disabled. Only for callers whose credentials were
		already verified - otherwise it would turn a login attempt into an account-state probe.
	*/
	sdl::V1_0::imtauth::CAuthorizationPayload CreateAccountDisabledResponse(const QByteArray& login) const;
	/**
		Response for a locked account; the message tells how long the lock lasts.
		param remainingLockoutSecs negative if the account stays locked until an administrator unlocks it.
	*/
	sdl::V1_0::imtauth::CAuthorizationPayload CreateAccountLockedResponse(const QByteArray& login, qint64 remainingLockoutSecs, QString& errorMessage, const QByteArray& languageId = QByteArray()) const;
	/**
		Registers a failed attempt and answers it: the lock message when this attempt locked the account,
		otherwise the invalid login or password message with the number of attempts left.
		\param login		The account the attempt counts for
		\param enteredName	The name the message shows, as it was entered (an e-mail must not show the login); empty:  login
	*/
	sdl::V1_0::imtauth::CAuthorizationPayload CreateFailedAttemptResponse(
				const QByteArray& login,
				QString& errorMessage,
				const QByteArray& languageId = QByteArray(),
				bool isSecondFactor = false,
				const QByteArray& enteredName = QByteArray()) const;
	/**
		Answers a sign-in of a login without a loadable user like a wrong password: the internal credential check is
		still run, so its duration does not tell whether the login exists.
	*/
	sdl::V1_0::imtauth::CAuthorizationPayload CreateUnknownUserResponse(const QByteArray& login, const QByteArray& password, QString& errorMessage, const QByteArray& languageId = QByteArray()) const;
	/**
		Checks the password in the enabled systems of the user, in their order; \a activeSystemId receives the system
		that accepted it. A user without an enabled system is refused after the work of a credential check, so its
		answer takes as long as one for a wrong password.
	*/
	bool CheckUserCredential(const imtauth::IUserInfo& userInfo, const QByteArray& login, const QByteArray& password, QByteArray& activeSystemId) const;
	/**
		Runs the internal credential check only for its duration; its result is not used.
	*/
	void SpendCredentialCheck(const QByteArray& login, const QByteArray& password) const;
	/**
		Object ID of the user who signs in as  name: the login, or the e-mail of one account. Empty if unknown.
	*/
	QByteArray FindSignInUser(const QByteArray& name) const;
	/**
		Translates a message of the controller into \a languageId (context \c CAuthorizationControllerComp).
	*/
	QString Translate(const char* text, const QByteArray& languageId) const;
	/**
		Duration text "N seconds/minutes/hours" in \a languageId.
	*/
	QString FormatDuration(qint64 secs, const QByteArray& languageId) const;
	bool IsAccountLocked(const QByteArray& login, qint64* remainingLockoutSecsPtr = nullptr) const;
	void RegisterAccessAttempt(const QByteArray& login, bool successful) const;
	sdl::V1_0::imtauth::CAuthorizationPayload CreateAuthorizationSuccessfulResponse(
				imtauth::CUserInfo& userInfo,
				const QByteArray& systemId,
				const QByteArray& productId,
				QString& errorMessage) const;
	/**
		Lifetime of the password of a sign-in; an account of an external system is left to that system.
		\param expiresInDays	Days until the password expires if the user is to be warned, otherwise -1.
		\return False if the password only opens the password change (\a payload) or nothing any more (\a errorMessage).
	*/
	bool CheckPasswordLifetime(
				const imtauth::IUserInfo& userInfo,
				const QByteArray& systemId,
				const QByteArray& productId,
				const QByteArray& languageId,
				int& expiresInDays,
				sdl::V1_0::imtauth::CAuthorizationPayload& payload,
				QString& errorMessage) const;
	sdl::V1_0::imtauth::CAuthorizationPayload CreatePasswordSignInResponse(
				imtauth::CUserInfo& userInfo,
				const QByteArray& systemId,
				const QByteArray& productId,
				int expiresInDays,
				QString& errorMessage) const;

	/**
		Second factor of a sign-in whose password was right.
		\return True if the sign-in may go on; otherwise \a payload asks for the code or for the setup of a second factor,
				or \a errorMessage refuses the sign-in (a wrong code counts as a failed attempt).
	*/
	bool CheckSecondFactor(
				const QByteArray& userObjectId,
				const imtauth::IUserInfo& userInfo,
				const QByteArray& login,
				const QByteArray& mfaCode,
				const QByteArray& languageId,
				sdl::V1_0::imtauth::CAuthorizationPayload& payload,
				QString& errorMessage) const;

	/**
		Second factor of an external sign-in. The result is given back to the external login controller while a code is
		awaited, so the client can send it with the same login ID.
		\return True if the sign-in may go on; otherwise \a response is the answer to the client.
	*/
	bool CheckExternalSecondFactor(
				const QByteArray& loginId,
				imtauth::IExternalLoginController::LoginResult result,
				const imtauth::CUserInfo& userInfo,
				const QByteArray& mfaCode,
				sdl::V1_0::imtauth::CExternalLoginPayload& response) const;

	/**
		Sign-in with a password, the same for Authorization and UserToken.
	*/
	sdl::V1_0::imtauth::CAuthorizationPayload AuthorizeWithPassword(
				const istd::TNullableValue<sdl::V1_0::imtauth::CAuthorizationInput>& inputArgument,
				const imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const;

	/**
		Check login and password of a second factor operation, with the same lockout as the sign-in.
		\return False with \a message if the user is unknown, the password is wrong, the account is locked or disabled.
	*/
	bool AuthenticateForMfa(
				const istd::TNullableValue<sdl::V1_0::imtauth::CMfaCredentialsInput>& inputArgument,
				QByteArray& userObjectId,
				imtbase::IObjectCollection::DataPtr& userDataPtr,
				QByteArray& login,
				QByteArray& code,
				QString& message) const;

	// reimplemented (sdl::V1_0::imtauth::CAuthorizationGqlHandlerCompBase)
	virtual sdl::V1_0::imtauth::CAuthorizationPayload OnAuthorization(
				const sdl::V1_0::imtauth::CAuthorizationGqlRequest& authorizationRequest,
				const imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CAuthorizationPayload OnUserToken(
				const sdl::V1_0::imtauth::CUserTokenGqlRequest& userTokenRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CLogoutPayload OnLogout(
				const sdl::V1_0::imtauth::CLogoutGqlRequest& logoutRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CPermissionList OnGetPermissions(
				const sdl::V1_0::imtauth::CGetPermissionsGqlRequest& getPermissionsRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CExternalLoginProviderList OnGetExternalLoginProviders(
				const sdl::V1_0::imtauth::CGetExternalLoginProvidersGqlRequest& getExternalLoginProvidersRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CFindExternalLoginProviderPayload OnFindExternalLoginProvider(
				const sdl::V1_0::imtauth::CFindExternalLoginProviderGqlRequest& findExternalLoginProviderRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CSystemUseNotification OnGetSystemUseNotification(
				const sdl::V1_0::imtauth::CGetSystemUseNotificationGqlRequest& getSystemUseNotificationRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CExternalIdentityList OnGetExternalIdentities(
				const sdl::V1_0::imtauth::CGetExternalIdentitiesGqlRequest& getExternalIdentitiesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CBeginExternalLoginPayload OnBeginExternalLogin(
				const sdl::V1_0::imtauth::CBeginExternalLoginGqlRequest& beginExternalLoginRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CExternalLoginPayload OnCompleteExternalLogin(
				const sdl::V1_0::imtauth::CCompleteExternalLoginGqlRequest& completeExternalLoginRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CExternalLoginCallbackPayload OnHandleExternalLoginCallback(
				const sdl::V1_0::imtauth::CHandleExternalLoginCallbackGqlRequest& handleExternalLoginCallbackRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CUnlinkExternalIdentityPayload OnUnlinkExternalIdentity(
				const sdl::V1_0::imtauth::CUnlinkExternalIdentityGqlRequest& unlinkExternalIdentityRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CMfaStatusPayload OnGetMfaStatus(
				const sdl::V1_0::imtauth::CGetMfaStatusGqlRequest& getMfaStatusRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CSpaceAccessPayload OnGetSpaceAccess(
				const sdl::V1_0::imtauth::CGetSpaceAccessGqlRequest& getSpaceAccessRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CMfaEnrollmentPayload OnBeginMfaEnrollment(
				const sdl::V1_0::imtauth::CBeginMfaEnrollmentGqlRequest& beginMfaEnrollmentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CMfaRecoveryCodesPayload OnCompleteMfaEnrollment(
				const sdl::V1_0::imtauth::CCompleteMfaEnrollmentGqlRequest& completeMfaEnrollmentRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CMfaRecoveryCodesPayload OnRegenerateMfaRecoveryCodes(
				const sdl::V1_0::imtauth::CRegenerateMfaRecoveryCodesGqlRequest& regenerateMfaRecoveryCodesRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CMfaResultPayload OnDisableMfa(
				const sdl::V1_0::imtauth::CDisableMfaGqlRequest& disableMfaRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;
	virtual sdl::V1_0::imtauth::CMfaResultPayload OnResetUserMfa(
				const sdl::V1_0::imtauth::CResetUserMfaGqlRequest& resetUserMfaRequest,
				const ::imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const override;

	/**
		User of the request authenticated with a session token, empty for anonymous callers and personal access tokens.
	*/
	QByteArray GetSessionUserId(const imtgql::CGqlRequest& gqlRequest) const;

	/**
		Whether ResetUserMfa is decided by a configured permission (CommandPermissions and PermissionChecker) instead of
		the administrator flag.
	*/
	bool IsResetPermissionConfigured() const;

	/**
		A wrong code of a second factor operation: an audit event and a failed attempt of the lockout.
	*/
	void ReportWrongSecondFactorCode(const QByteArray& login) const;

	// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)
	virtual bool CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

protected:
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_userConnectionCollectionCompPtr);
	I_REF(imtauth::IJwtSessionController, m_jwtSessionControllerCompPtr);
	I_REF(imtauth::IPersonalAccessTokenManager, m_personalAccessTokenManagerCompPtr);
	I_MULTIREF(imtauth::ICredentialController, m_credentialControllersCompPtr);
	I_REF(imtauth::IAccountLockoutController, m_accountLockoutControllerCompPtr);
	I_REF(imtauth::ISecurityAuditLog, m_securityAuditLogCompPtr);
	I_MULTIATTR(QByteArray, m_systemIdsAttrPtr);
	I_ATTR(QByteArray, m_patPrefixAttrPtr);
};


} // namespace imtauthgql

