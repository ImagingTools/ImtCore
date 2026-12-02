// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/istd.h>
#include <istd/TNullableValue.h>

// ImtCore includes
#include <imtservergql/CGqlRequestHandlerCompBase.h>
#include <imtbase/IObjectCollection.h>
#include <imtcrypt/IHashGenerator.h>
#include <imtauth/ICredentialController.h>
#include <imtauth/IAccountLockoutController.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/IJwtSessionController.h>
#include <imtauth/IPasswordPolicy.h>
#include <imtauth/IPersonalAccessTokenManager.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/IDelegatedAccess.h>
#include <imtauth/IRoleInfoProvider.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauth/IMfaManager.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Authorization_fwd.h>


namespace imtauthgql
{


class CAuthorizationControllerComp: public sdl::V1_0::imtauth::CAuthorizationGqlHandlerCompBase
{
public:
	typedef sdl::V1_0::imtauth::CAuthorizationGqlHandlerCompBase BaseClass;

	I_BEGIN_COMPONENT(CAuthorizationControllerComp);
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "User collection", true, "UserCollection");
		I_ASSIGN(m_userConnectionCollectionCompPtr, "UserConnectionCollection", "User connection collection", false, "UserConnectionCollection");
		I_ASSIGN_MULTI_0(m_credentialControllersCompPtr, "CredentialControllers", "Credential Controllers", true);
		I_ASSIGN(m_accountLockoutControllerCompPtr, "AccountLockoutController", "Account lockout controller limiting consecutive invalid access attempts", false, "AccountLockoutController");
		I_ASSIGN_MULTI_0(m_systemIdsAttrPtr, "SystemIds", "System-IDs", true);
		I_ASSIGN(m_jwtSessionControllerCompPtr, "JwtSessionController", "JWT session controller", false, "JwtSessionController");
		I_ASSIGN(m_personalAccessTokenManagerCompPtr, "PersonalAccessTokenManager", "Personal access token manager", false, "PersonalAccessTokenManager");
		I_ASSIGN(m_patPrefixAttrPtr, "PatPrefix", "Personal access token prefix", false, "imt_pat_");
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Tenant manager", false, "TenantManager");
		I_ASSIGN(m_tenantMembershipManagerCompPtr, "TenantMembershipManager", "Tenant membership manager", false, "TenantMembershipManager");
		I_ASSIGN(m_bindingManagerCompPtr, "BindingManager", "Tenant entity binding manager for tenant-scoped adaptation of user roles/groups/permissions", false, "TenantEntityBindingManager");
		I_ASSIGN(m_delegatedAccessCompPtr, "DelegatedAccess", "Permissions given to the users by the contracts of the organizations", false, "ContractDelegatedAccess");
		I_ASSIGN(m_roleInfoProviderCompPtr, "RoleInfoProvider", "Role info provider (used for delegated role product validation)", false, "RoleInfoProvider");
		I_ASSIGN(m_passwordPolicyCompPtr, "PasswordPolicy", "Password policy for password lifetime checks", false, "PasswordPolicy");
		I_ASSIGN(m_externalLoginControllerCompPtr, "ExternalLoginController", "Sign-in with external identity providers", false, "ExternalLoginController");
		I_ASSIGN(m_mfaManagerCompPtr, "MfaManager", "Second factor of the sign-in with a password (TOTP and recovery codes)", false, "MfaManager");
	I_END_COMPONENT;

protected:
	bool ParseDataFromGqlRequest(const imtgql::CGqlRequest& gqlRequest, QByteArray& login, QByteArray& password, QByteArray& productId) const;
	QByteArray GetUserObjectId(const QByteArray& login) const;
	bool CheckCredential(const QByteArray& systemId, const QByteArray& login, const QByteArray& password) const;
	QByteArrayList CalculateGlobalPermissions(const imtauth::IUserInfo& userInfo, const QByteArray& userId, const QByteArray& productId) const;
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
	*/
	sdl::V1_0::imtauth::CAuthorizationPayload CreateFailedAttemptResponse(const QByteArray& login, QString& errorMessage, const QByteArray& languageId = QByteArray()) const;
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
	sdl::V1_0::imtauth::CAuthorizationPayload CreateAuthorizationResponseWithLifetimeCheck(
				imtauth::CUserInfo& userInfo,
				const QByteArray& systemId,
				const QByteArray& productId,
				QString& errorMessage) const;

	/**
		Second factor of a sign-in whose password was right.
		eturn True if the sign-in may go on; otherwise  payload asks for the code or for the setup of a second factor,
				or  errorMessage refuses the sign-in (a wrong code counts as a failed attempt).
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
		Sign-in with a password, the same for Authorization and UserToken.
	*/
	sdl::V1_0::imtauth::CAuthorizationPayload AuthorizeWithPassword(
				const istd::TNullableValue<sdl::V1_0::imtauth::CAuthorizationInput>& inputArgument,
				const imtgql::CGqlRequest& gqlRequest,
				QString& errorMessage) const;

	/**
		Check login and password of a second factor operation, with the same lockout as the sign-in.
		eturn False with  message if the user is unknown, the password is wrong, the account is locked or disabled.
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

	// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)
	virtual bool CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const override;

protected:
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtbase::IObjectCollection, m_userConnectionCollectionCompPtr);
	I_REF(imtauth::IJwtSessionController, m_jwtSessionControllerCompPtr);
	I_REF(imtauth::IPersonalAccessTokenManager, m_personalAccessTokenManagerCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_tenantMembershipManagerCompPtr);
	I_REF(imtauth::ITenantEntityBindingManager, m_bindingManagerCompPtr);
	I_REF(imtauth::IDelegatedAccess, m_delegatedAccessCompPtr);
	I_REF(imtauth::IRoleInfoProvider, m_roleInfoProviderCompPtr);
	I_REF(imtauth::IPasswordPolicy, m_passwordPolicyCompPtr);
	I_MULTIREF(imtauth::ICredentialController, m_credentialControllersCompPtr);
	I_REF(imtauth::IAccountLockoutController, m_accountLockoutControllerCompPtr);
	I_REF(imtauth::IExternalLoginController, m_externalLoginControllerCompPtr);
	I_REF(imtauth::IMfaManager, m_mfaManagerCompPtr);
	I_MULTIATTR(QByteArray, m_systemIdsAttrPtr);
	I_ATTR(QByteArray, m_patPrefixAttrPtr);
};


} // namespace imtauthgql

