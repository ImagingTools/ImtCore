// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CAuthorizationControllerComp.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Authorization.h>


// ACF includes
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/ExternalHttp.h>
#include <imtauth/SecurityAudit.h>
#include <imtauth/CUserConnectionInfo.h>
#include <imtauth/ITenantInfo.h>
#include <imtauth/UserIdentifiers.h>
#include <imtauthgql/imtauthgql.h>
#include <imtgql/CGqlRequestContextManager.h>
#include <imtgql/imtgql.h>


namespace imtauthgql
{


// reimplemented (imtauthgql::ISpaceAccessProvider)

bool CAuthorizationControllerComp::GetSpaceAccess(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			imtbase::TenantType tenantType,
			SpaceAccess& access) const
{
	access = SpaceAccess();

	// A personal access token is bound by its scopes, which the permissions of a space would bypass
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr && gqlContextPtr->HasPermissionBoundary()){
		access.hasPermissionBoundary = true;
		access.permissionBoundary = gqlContextPtr->GetPermissionBoundary();
	}

	const QByteArray userId = GetSessionUserId(gqlRequest);
	if (userId.isEmpty() || tenantId.isEmpty()){
		access.errorMessage = QStringLiteral("The space is not known or the request carries no user session");

		return true;
	}

	// Nobody works in the space of the system documents: the superuser changes them without entering it
	if (tenantType == imtbase::TT_SYSTEM){
		access.errorMessage = QStringLiteral("The space of the system documents cannot be entered");

		return true;
	}

	if (!m_userCollectionCompPtr.IsValid()){
		return false;
	}

	// The permissions in another space come from the stored user, not from the one adapted to the space of the session
	imtbase::IObjectCollection::DataPtr userDataPtr;
	const imtauth::IUserInfo* userInfoPtr = m_userCollectionCompPtr->GetObjectData(userId, userDataPtr)
				? dynamic_cast<const imtauth::IUserInfo*>(userDataPtr.GetPtr())
				: nullptr;
	if (userInfoPtr == nullptr){
		return false;
	}

	const QByteArray productId = (gqlContextPtr != nullptr) ? gqlContextPtr->GetProductId() : QByteArray();
	const bool isAdmin = userInfoPtr->IsAdmin();

	if (tenantType == imtbase::TT_USER){
		if (tenantId != userId){
			imtbase::IObjectCollection::DataPtr ownerDataPtr;
			if (!isAdmin || !m_userCollectionCompPtr->GetObjectData(tenantId, ownerDataPtr)){
				access.errorMessage = QStringLiteral("The personal space is not available");

				return true;
			}
		}

		// What a request in the personal space is checked against: the roles bound to no organization
		bool isComplete = true;
		const QByteArrayList permissions = GetEffectiveUserPermissions(
					userId,
					*userInfoPtr,
					QByteArray(),
					productId,
					m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr,
					nullptr,
					m_roleInfoProviderCompPtr.IsValid() ? m_roleInfoProviderCompPtr.GetPtr() : nullptr,
					&isComplete);

		// A binding that could not be read may hide a role of an organization among the global ones
		if (!isComplete){
			return false;
		}

		access.hasAccess = true;
		access.permissions = permissions;

		return true;
	}

	if (!m_tenantManagerCompPtr.IsValid()){
		return false;
	}

	bool isRead = true;
	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId, &isRead);
	if (!isRead){
		return false;
	}

	if (!tenantPtr.IsValid()){
		access.errorMessage = QStringLiteral("Organization not found");

		return true;
	}

	if (!tenantPtr->IsActive()){
		access.errorMessage = QStringLiteral("The organization is not active");

		return true;
	}

	const bool isMember = imtauth::IsOrganizationMember(
				tenantId,
				tenantPtr->GetOwnerId(),
				tenantPtr->GetCreatorId(),
				userId,
				m_tenantMembershipManagerCompPtr.IsValid() ? m_tenantMembershipManagerCompPtr.GetPtr() : nullptr,
				&access.organizationPermissions,
				&isRead);
	if (!isRead){
		access = SpaceAccess();

		return false;
	}

	if (!isMember && !isAdmin){
		access.errorMessage = QStringLiteral("You are not an active member of this organization");

		return true;
	}

	if (!isMember){
		access.organizationPermissions = {imtauth::s_organizationManagementPermission};
	}

	const QByteArrayList tenantPermissions = tenantPtr->GetTenantPermissions();
	access.hasAccess = true;
	access.tenantPermissions = tenantPermissions;
	access.permissions = CalculateTenantPermissions(
				userId,
				*userInfoPtr,
				tenantId,
				productId,
				tenantPermissions,
				tenantPtr->GetOwnerId() == userId,
				nullptr);

	return true;
}


// protected methods

bool CAuthorizationControllerComp::IsSystemUseNotificationAccepted(
			const istd::TNullableValue<bool>& accepted,
			const QByteArray& languageId,
			QString& errorMessage) const
{
	if (!IsSystemUseNotificationAcknowledgmentRequired() || (accepted.HasValue() && *accepted)){
		return true;
	}

	errorMessage = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "Accept the system use notification to sign in"), languageId);

	return false;
}


QString CAuthorizationControllerComp::GetSystemUseNotificationText() const
{
	if (!m_systemUseNotificationTextParamCompPtr.IsValid()){
		return QString();
	}

	return m_systemUseNotificationTextParamCompPtr->GetText().trimmed();
}


bool CAuthorizationControllerComp::IsSystemUseNotificationAcknowledgmentRequired() const
{
	return
				m_systemUseNotificationAcknowledgmentParamCompPtr.IsValid() &&
				m_systemUseNotificationAcknowledgmentParamCompPtr->IsEnabled() &&
				!GetSystemUseNotificationText().isEmpty();
}


QByteArray CAuthorizationControllerComp::GetUserObjectId(const QByteArray& login) const
{
	imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
	fieldFilter.fieldId = "Id";
	fieldFilter.filterValue = login;

	imtbase::IComplexCollectionFilter::FilterExpression groupFilter;
	groupFilter.fieldFilters << fieldFilter;

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(groupFilter);

	iprm::CParamsSet filterParam;
	filterParam.SetEditableParameter("ComplexFilter", &complexFilter);

	imtbase::IObjectCollection::Ids userIds = m_userCollectionCompPtr->GetElementIds(0, -1, &filterParam);
	if (userIds.isEmpty()){
		return QByteArray();
	}

	return userIds[0];
}


bool CAuthorizationControllerComp::CheckCredential(
			const QByteArray& systemId,
			const QByteArray& login,
			const QByteArray& password) const
{
	int index = m_systemIdsAttrPtr.FindValue(systemId);
	const QByteArray errorMessage = QStringLiteral("System-ID '%1' cannot found").arg(systemId).toUtf8();
	Q_ASSERT_X(index >= 0, "CAuthorizationControllerComp::CreateInternalResponse", errorMessage.constData());

	const imtauth::ICredentialController* credentialControllerPtr = m_credentialControllersCompPtr[index];
	Q_ASSERT_X(credentialControllerPtr != nullptr, "CAuthorizationControllerComp::CreateInternalResponse", "Invalid credential controller");

	return credentialControllerPtr->CheckCredential(login, password);
}


QByteArrayList CAuthorizationControllerComp::CalculateGlobalPermissions(
			const imtauth::IUserInfo& userInfo,
			const QByteArray& userId,
			const QByteArray& productId) const
{
	// As a request in the personal space is checked (\see GetSpaceAccess): the roles bound to no organization
	QByteArrayList globalPermissions = GetEffectiveUserPermissions(
				userId,
				userInfo,
				QByteArray(),
				productId,
				m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr,
				nullptr,
				m_roleInfoProviderCompPtr.IsValid() ? m_roleInfoProviderCompPtr.GetPtr() : nullptr);

	globalPermissions.removeAll(QByteArray());
	std::sort(globalPermissions.begin(), globalPermissions.end());
	globalPermissions.erase(std::unique(globalPermissions.begin(), globalPermissions.end()), globalPermissions.end());

	return globalPermissions;
}


QByteArrayList CAuthorizationControllerComp::CalculateTenantPermissions(
			const QByteArray& userId,
			const imtauth::IUserInfo& userInfo,
			const QByteArray& tenantId,
			const QByteArray& productId,
			const QByteArrayList& tenantPermissions,
			bool holdsWholeScope,
			const imtauth::IDelegatedAccess* delegatedAccessPtr) const
{
	// Within an organization only its scope applies: the owner holds all of it, an empty scope grants nothing
	if (holdsWholeScope){
		return tenantPermissions;
	}

	const QByteArrayList userPermissions = GetEffectiveUserPermissions(
				userId,
				userInfo,
				tenantId,
				productId,
				m_bindingManagerCompPtr.IsValid() ? m_bindingManagerCompPtr.GetPtr() : nullptr,
				delegatedAccessPtr,
				m_roleInfoProviderCompPtr.IsValid() ? m_roleInfoProviderCompPtr.GetPtr() : nullptr);

	const QSet<QByteArray> tenantSet(tenantPermissions.begin(), tenantPermissions.end());
	QByteArrayList permissions;
	for (const QByteArray& permissionId : userPermissions){
		if (tenantSet.contains(permissionId)){
			permissions.push_back(permissionId);
		}
	}

	return permissions;
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::CreateInvalidLoginOrPasswordResponse(
			const QByteArray& login,
			QString& errorMessage,
			const QByteArray& languageId,
			int remainingAttempts,
			qint64 lockoutDurationSecs) const
{
	errorMessage = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "Invalid login or password. Login: '%1'"), languageId).arg(QString::fromUtf8(login));

	// The lock must not come as a surprise: every failed attempt tells how many are left
	if (remainingAttempts > 0){
		if (lockoutDurationSecs > 0){
			errorMessage += QStringLiteral(". ") + Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "Attempts left before the account is locked for %1: %2."), languageId)
						.arg(FormatDuration(lockoutDurationSecs, languageId))
						.arg(remainingAttempts);
		}
		else{
			errorMessage += QStringLiteral(". ") + Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "Attempts left before the account is locked until an administrator unlocks it: %1."), languageId)
						.arg(remainingAttempts);
		}
	}

	SendErrorMessage(0, errorMessage, "imtgql::CAuthorizationControllerComp");

	return sdl::V1_0::imtauth::CAuthorizationPayload();
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::CreateAccountDisabledResponse(
			const QByteArray& login) const
{
	// Only reached once the credentials were verified, so naming the account state
	// discloses nothing the caller has not already proven. Reported through the
	// payload, not through errorMessage: a non-empty errorMessage makes the
	// generated handler drop the payload, and with it the flag.
	SendWarningMessage(0,
					QStringLiteral("Authorization denied for disabled account. Login: '%1'").arg(login),
					"imtgql::CAuthorizationControllerComp");
	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_signInDenied,
				imtauth::ISecurityAuditLog::O_FAILURE,
				login,
				login,
				QStringLiteral("Account disabled"));

	sdl::V1_0::imtauth::CAuthorizationPayload payload;
	payload.accountDisabled = true;

	return payload;
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::CreateAccountLockedResponse(
			const QByteArray& login,
			qint64 remainingLockoutSecs,
			QString& errorMessage,
			const QByteArray& languageId) const
{
	// The user reads this message, so it says when to try again rather than only that the account is locked.
	QString retryText;
	if (remainingLockoutSecs < 0){
		retryText = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "It stays locked until an administrator unlocks it."), languageId);
	}
	else{
		retryText = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "Try again in %1."), languageId).arg(FormatDuration(remainingLockoutSecs, languageId));
	}

	errorMessage = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "Too many invalid sign-in attempts. The account is locked. %1"), languageId).arg(retryText);
	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_signInDenied,
				imtauth::ISecurityAuditLog::O_FAILURE,
				login,
				login,
				QStringLiteral("Account locked"));
	SendErrorMessage(0, QStringLiteral("%1 Login: '%2'").arg(errorMessage, QString::fromUtf8(login)), "imtgql::CAuthorizationControllerComp");

	return sdl::V1_0::imtauth::CAuthorizationPayload();
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::CreateFailedAttemptResponse(
			const QByteArray& login,
			QString& errorMessage,
			const QByteArray& languageId,
			bool isSecondFactor,
			const QByteArray& enteredName) const
{
	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				isSecondFactor ? imtauth::SecurityAuditEvents::s_secondFactorVerification : imtauth::SecurityAuditEvents::s_passwordVerification,
				imtauth::ISecurityAuditLog::O_FAILURE,
				login,
				login,
				isSecondFactor ? QStringLiteral("Wrong or used code of the second factor") : QStringLiteral("Invalid login or password"));

	RegisterAccessAttempt(login, false);

	qint64 remainingLockoutSecs = 0;
	if (IsAccountLocked(login, &remainingLockoutSecs)){
		return CreateAccountLockedResponse(login, remainingLockoutSecs, errorMessage, languageId);
	}

	int remainingAttempts = -1;
	qint64 lockoutDurationSecs = -1;
	if (m_accountLockoutControllerCompPtr.IsValid()){
		remainingAttempts = m_accountLockoutControllerCompPtr->GetRemainingAttempts(login, &lockoutDurationSecs);
	}

	return CreateInvalidLoginOrPasswordResponse(enteredName.isEmpty() ? login : enteredName, errorMessage, languageId, remainingAttempts, lockoutDurationSecs);
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::CreateUnknownUserResponse(
			const QByteArray& login,
			const QByteArray& password,
			QString& errorMessage,
			const QByteArray& languageId) const
{
	SpendCredentialCheck(login, password);

	return CreateFailedAttemptResponse(login, errorMessage, languageId);
}


bool CAuthorizationControllerComp::CheckUserCredential(
			const imtauth::IUserInfo& userInfo,
			const QByteArray& login,
			const QByteArray& password,
			QByteArray& activeSystemId) const
{
	bool isChecked = false;
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : userInfo.GetSystemInfos()){
		if (systemInfo.enabled){
			isChecked = true;

			if (CheckCredential(systemInfo.systemId, login, password)){
				activeSystemId = systemInfo.systemId;

				return true;
			}
		}
	}

	// A user without an enabled system cannot sign in, but the answer must take as long as for a wrong password
	if (!isChecked){
		SpendCredentialCheck(login, password);
	}

	return false;
}


void CAuthorizationControllerComp::SpendCredentialCheck(const QByteArray& login, const QByteArray& password) const
{
	const int internalIndex = m_systemIdsAttrPtr.FindValue(QByteArray());
	if (internalIndex >= 0 && internalIndex < m_credentialControllersCompPtr.GetCount()){
		CheckCredential(QByteArray(), login, password);
	}
}


QByteArray CAuthorizationControllerComp::FindSignInUser(const QByteArray& name) const
{
	bool isRead = true;
	const QByteArray retVal = imtauth::UserIdentifiers::FindUserBySignInName(*m_userCollectionCompPtr, name, &isRead);
	if (!isRead){
		SendErrorMessage(0, QStringLiteral("The users cannot be read to find the account of a sign-in"), "CAuthorizationControllerComp");
	}

	return retVal;
}


QString CAuthorizationControllerComp::Translate(const char* text, const QByteArray& languageId) const
{
	// Without a language of the caller the text stays English, not the language of the server
	if (languageId.isEmpty()){
		return QString::fromUtf8(text);
	}

	return QString::fromUtf8(iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), text, languageId, "CAuthorizationControllerComp"));
}


QString CAuthorizationControllerComp::FormatDuration(qint64 secs, const QByteArray& languageId) const
{
	if (secs < 60){
		return (secs <= 1)
					? Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "1 second"), languageId)
					: Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "%1 seconds"), languageId).arg(secs);
	}

	const qint64 minutes = (secs + 59) / 60;
	if (minutes < 120){
		return (minutes == 1)
					? Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "1 minute"), languageId)
					: Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "%1 minutes"), languageId).arg(minutes);
	}

	return Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "%1 hours"), languageId).arg((minutes + 59) / 60);
}


bool CAuthorizationControllerComp::IsAccountLocked(const QByteArray& login, qint64* remainingLockoutSecsPtr) const
{
	if (!m_accountLockoutControllerCompPtr.IsValid()){
		return false;
	}

	return m_accountLockoutControllerCompPtr->IsAccountLocked(login, remainingLockoutSecsPtr);
}


void CAuthorizationControllerComp::RegisterAccessAttempt(const QByteArray& login, bool successful) const
{
	if (!m_accountLockoutControllerCompPtr.IsValid()){
		return;
	}

	if (successful){
		m_accountLockoutControllerCompPtr->RegisterSuccessfulAttempt(login);
	}
	else{
		m_accountLockoutControllerCompPtr->RegisterFailedAttempt(login);
	}
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::CreateAuthorizationSuccessfulResponse(
			imtauth::CUserInfo& userInfo,
			const QByteArray& systemId,
			const QByteArray& productId,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CAuthorizationPayload payload;

	QByteArray login = userInfo.GetId();
	QByteArray objectId = GetUserObjectId(login);
	Q_ASSERT(!objectId.isEmpty());
	if (objectId.isEmpty()){
		errorMessage = QStringLiteral("Unable to create authorization request. Error: User with login '%1' does not exists").arg(login);
		return payload;
	}

	QByteArray tokenValue = QUuid::createUuid().toByteArray(QUuid::WithoutBraces);

	payload.token = tokenValue;
	payload.username = login;
	payload.userId = objectId;
	payload.systemId = systemId;
	payload.isSuperuser = userInfo.IsAdmin();

	// The sign-in opens the personal space: its permissions, as the server checks them there
	if (!productId.isEmpty()){
		QByteArrayList globalPermissions = CalculateGlobalPermissions(userInfo, objectId, productId);
		payload.permissions = globalPermissions.join(';');
	}

	if (m_jwtSessionControllerCompPtr.IsValid()){
		imtauth::IJwtSessionController::UserSession userSession;
		// Every sign-in ends here: the session belongs to the server the request came through
		const imtgql::IGqlContext* requestContextPtr = imtgql::CGqlRequestContextManager::GetContext();
		userSession.productId = requestContextPtr != nullptr ? requestContextPtr->GetServerProductId() : QByteArray();
		if (!m_jwtSessionControllerCompPtr->CreateNewSession(objectId, QByteArray(), userSession)){
			errorMessage = QStringLiteral("Unable to create a session for the user '%1'").arg(QString::fromUtf8(login));
			return payload;
		}

		payload.refreshToken = userSession.refreshToken;
		payload.token = userSession.accessToken;
		payload.userId = userSession.userId;
	}

	if (m_userConnectionCollectionCompPtr.IsValid()){
		istd::TDelPtr<imtauth::CUserConnectionInfo> userConnectionInfoPtr;
		userConnectionInfoPtr.SetPtr(new imtauth::CUserConnectionInfo);

		userConnectionInfoPtr->SetUserId(objectId);
		userConnectionInfoPtr->SetLastConnection(QDateTime::currentDateTimeUtc());

		// One row per user, written in place: the first sign-in inserts it
		if (!m_userConnectionCollectionCompPtr->SetObjectData(objectId, *userConnectionInfoPtr.GetPtr())){
			SendWarningMessage(0, QStringLiteral("The last sign-in of the user '%1' could not be stored").arg(QString::fromUtf8(objectId)), "imtgql::CAuthorizationControllerComp");
		}
	}

	return payload;
}


bool CAuthorizationControllerComp::CheckPasswordLifetime(
			const imtauth::IUserInfo& userInfo,
			const QByteArray& systemId,
			const QByteArray& productId,
			const QByteArray& languageId,
			int& expiresInDays,
			sdl::V1_0::imtauth::CAuthorizationPayload& payload,
			QString& errorMessage) const
{
	expiresInDays = -1;

	int daysUntilExpiration = -1;
	imtauth::IPasswordPolicy::LifetimeStatus lifetimeStatus = imtauth::IPasswordPolicy::LS_OK;

	// Password lifetime is only evaluated for password-based accounts of the internal system;
	// externally managed users (e.g. LDAP) are governed by their own system.
	if (m_passwordPolicyCompPtr.IsValid() && systemId.isEmpty()){
		lifetimeStatus = m_passwordPolicyCompPtr->GetPasswordLifetimeStatus(userInfo, daysUntilExpiration);
	}

	if (lifetimeStatus == imtauth::IPasswordPolicy::LS_TEMPORARY_EXPIRED){
		// The user cannot help himself: the expired password is refused by the password change too
		errorMessage = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "Your temporary password has expired. Ask your administrator for a new one."), languageId);
		SendErrorMessage(0,
						QStringLiteral("The temporary password has expired. Login: '%1'").arg(QString::fromUtf8(userInfo.GetId())),
						"imtgql::CAuthorizationControllerComp");
		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_signInDenied,
					imtauth::ISecurityAuditLog::O_FAILURE,
					userInfo.GetId(),
					userInfo.GetId(),
					QStringLiteral("Temporary password expired"),
					productId);

		return false;
	}

	if (lifetimeStatus == imtauth::IPasswordPolicy::LS_EXPIRED || lifetimeStatus == imtauth::IPasswordPolicy::LS_CHANGE_REQUIRED){
		// Reported through the payload, not through errorMessage: a non-empty
		// errorMessage makes the generated handler drop the payload, and with it the flag.
		SendErrorMessage(0,
						QStringLiteral("The password has expired and must be changed. Login: '%1'").arg(userInfo.GetId()),
						"imtgql::CAuthorizationControllerComp");
		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_signInDenied,
					imtauth::ISecurityAuditLog::O_FAILURE,
					userInfo.GetId(),
					userInfo.GetId(),
					QStringLiteral("Password expired or must be changed"),
					productId);

		payload.passwordExpired = true;

		return false;
	}

	if (lifetimeStatus == imtauth::IPasswordPolicy::LS_EXPIRES_SOON){
		expiresInDays = daysUntilExpiration;
	}

	return true;
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::CreatePasswordSignInResponse(
			imtauth::CUserInfo& userInfo,
			const QByteArray& systemId,
			const QByteArray& productId,
			int expiresInDays,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CAuthorizationPayload payload = CreateAuthorizationSuccessfulResponse(userInfo, systemId, productId, errorMessage);
	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_signIn,
				errorMessage.isEmpty() ? imtauth::ISecurityAuditLog::O_SUCCESS : imtauth::ISecurityAuditLog::O_FAILURE,
				userInfo.GetId(),
				userInfo.GetId(),
				errorMessage.isEmpty() ? (systemId.isEmpty() ? QStringLiteral("Password") : QStringLiteral("External system '%1'").arg(QString::fromUtf8(systemId))) : errorMessage,
				productId);

	if (expiresInDays >= 0){
		payload.passwordExpired = false;
		payload.passwordExpiresInDays = expiresInDays;
	}

	return payload;
}


// reimplemented (sdl::V1_0::imtauth::CAuthorizationGqlHandlerCompBase)

sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::OnAuthorization(
			const sdl::V1_0::imtauth::CAuthorizationGqlRequest& authorizationRequest,
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return AuthorizeWithPassword(authorizationRequest.GetRequestedArguments().input, gqlRequest, errorMessage);
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::OnUserToken(
			const sdl::V1_0::imtauth::CUserTokenGqlRequest& userTokenRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	return AuthorizeWithPassword(userTokenRequest.GetRequestedArguments().input, gqlRequest, errorMessage);
}


bool CAuthorizationControllerComp::CheckSecondFactor(
			const QByteArray& userObjectId,
			const imtauth::IUserInfo& userInfo,
			const QByteArray& login,
			const QByteArray& mfaCode,
			const QByteArray& languageId,
			sdl::V1_0::imtauth::CAuthorizationPayload& payload,
			QString& errorMessage) const
{
	if (!m_mfaManagerCompPtr.IsValid()){
		return true;
	}

	bool isRead = true;
	const bool isEnrolled = m_mfaManagerCompPtr->IsEnrolled(userObjectId, &isRead);
	if (!isRead){
		// Unknown is not "not set up": the sign-in would skip the second factor
		errorMessage = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "The second factor cannot be checked at the moment. Please try again later."), languageId);

		return false;
	}

	if (!isEnrolled){
		if (!m_mfaManagerCompPtr->IsRequired(userInfo)){
			return true;
		}

		// The password was right, but the account may only be used with a second factor
		payload.mfaSetupRequired = true;
		payload.username = login;
		SendInfoMessage(0, QStringLiteral("Sign-in of '%1' waits for the setup of a second factor").arg(QString::fromUtf8(login)), "CAuthorizationControllerComp");

		return false;
	}

	if (mfaCode.trimmed().isEmpty()){
		payload.mfaRequired = true;
		payload.username = login;

		return false;
	}

	// Not every caller checks the lockout before the password (LDAP); a locked account may not guess codes
	qint64 remainingLockoutSecs = 0;
	if (IsAccountLocked(login, &remainingLockoutSecs)){
		payload = CreateAccountLockedResponse(login, remainingLockoutSecs, errorMessage, languageId);

		return false;
	}

	const imtauth::IMfaManager::VerificationResult result = m_mfaManagerCompPtr->VerifyCode(userObjectId, mfaCode);
	switch (result){
	case imtauth::IMfaManager::VR_ACCEPTED:
		return true;

	case imtauth::IMfaManager::VR_RECOVERY_CODE_ACCEPTED:
		SendInfoMessage(0, QStringLiteral("'%1' signed in with a recovery code").arg(QString::fromUtf8(login)), "CAuthorizationControllerComp");
		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_secondFactorVerification,
					imtauth::ISecurityAuditLog::O_SUCCESS,
					login,
					login,
					QStringLiteral("Recovery code used"));
		return true;

	case imtauth::IMfaManager::VR_UNAVAILABLE:
		errorMessage = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "The second factor cannot be checked at the moment. Please try again later."), languageId);
		return false;

	default:
		break;
	}

	// A wrong code counts like a wrong password, so the lockout also limits guessing of codes
	payload = CreateFailedAttemptResponse(login, errorMessage, languageId, true);
	payload.mfaRequired = true;
	if (!IsAccountLocked(login)){
		errorMessage = Translate(QT_TRANSLATE_NOOP("CAuthorizationControllerComp", "The code is wrong or was already used."), languageId);
	}

	return false;
}


bool CAuthorizationControllerComp::AuthenticateForMfa(
			const istd::TNullableValue<sdl::V1_0::imtauth::CMfaCredentialsInput>& inputArgument,
			QByteArray& userObjectId,
			imtbase::IObjectCollection::DataPtr& userDataPtr,
			QByteArray& login,
			QByteArray& code,
			QString& message) const
{
	if (!m_mfaManagerCompPtr.IsValid() || !m_userCollectionCompPtr.IsValid()){
		message = QStringLiteral("The second factor is not available on this server");
		return false;
	}

	if (!inputArgument.has_value() || !inputArgument->login || !inputArgument->password){
		message = QStringLiteral("Login and password are required");
		return false;
	}

	// The login, or the e-mail of the account
	const QByteArray enteredName = inputArgument->login->toUtf8();
	const QByteArray password = inputArgument->password->toUtf8();
	code = inputArgument->code ? inputArgument->code->toUtf8() : QByteArray();

	const QString invalidMessage = QStringLiteral("Invalid login or password");
	const QString lockedMessage = QStringLiteral("Too many invalid sign-in attempts. The account is locked.");

	userObjectId = FindSignInUser(enteredName);
	const imtauth::IUserInfo* userInfoPtr = nullptr;
	if (!userObjectId.isEmpty() && m_userCollectionCompPtr->GetObjectData(userObjectId, userDataPtr)){
		userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(userDataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr){
		if (IsAccountLocked(enteredName)){
			message = lockedMessage;
			return false;
		}

		// As long as a wrong password, so the answer does not tell whether the login exists
		SpendCredentialCheck(enteredName, password);
		RegisterAccessAttempt(enteredName, false);
		message = invalidMessage;
		return false;
	}

	// The lockout and the credentials count for the account, however it was named
	login = userInfoPtr->GetId();
	if (IsAccountLocked(login)){
		message = lockedMessage;
		return false;
	}

	QByteArray activeSystemId;
	if (!CheckUserCredential(*userInfoPtr, login, password, activeSystemId)){
		RegisterAccessAttempt(login, false);
		message = invalidMessage;
		return false;
	}

	if (!userInfoPtr->IsEnabled()){
		message = QStringLiteral("The account is disabled");
		return false;
	}

	return true;
}


bool CAuthorizationControllerComp::CheckExternalSecondFactor(
			const QByteArray& loginId,
			imtauth::IExternalLoginController::LoginResult result,
			const imtauth::CUserInfo& userInfo,
			const QByteArray& mfaCode,
			sdl::V1_0::imtauth::CExternalLoginPayload& response) const
{
	if (!m_mfaManagerCompPtr.IsValid()){
		return true;
	}

	// The provider has checked several factors already
	if (*m_trustExternalMultiFactorAttrPtr && result.isMultiFactorAuthenticated){
		return true;
	}

	const QByteArray login = userInfo.GetId();
	const QByteArray userObjectId = result.userId;

	sdl::V1_0::imtauth::CAuthorizationPayload mfaPayload;
	QString mfaError;
	if (CheckSecondFactor(userObjectId, userInfo, login, mfaCode, QByteArray(), mfaPayload, mfaError)){
		return true;
	}

	QString message = mfaError;
	QByteArray status = QByteArrayLiteral("Failed");

	if (mfaPayload.mfaSetupRequired.HasValue() && *mfaPayload.mfaSetupRequired){
		// The second factor is set up with the password (MfaCredentialsInput); without one the provider has to check it
		const bool hasPassword = !userInfo.GetSystemInfos().isEmpty();
		if (hasPassword){
			status = QByteArrayLiteral("MfaSetupRequired");
			message = QStringLiteral("Your account needs a second factor. Sign in with your password once to set it up.");
		}
		else{
			message = QStringLiteral("Your account needs a second factor. Sign in at the provider with a second factor, or ask your administrator.");
		}

		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_signInDenied,
					imtauth::ISecurityAuditLog::O_FAILURE,
					login,
					login,
					QStringLiteral("External sign-in without the required second factor"),
					result.productId);
	}
	else if (mfaPayload.mfaRequired.HasValue() && *mfaPayload.mfaRequired && !IsAccountLocked(login)){
		// Each return counts, with or without code, so a login cannot be kept open by asking again
		++result.secondFactorAttempts;
		if (m_externalLoginControllerCompPtr->ReturnLoginResult(loginId, result)){
			status = QByteArrayLiteral("MfaRequired");
		}
		else{
			message = QStringLiteral("Too many attempts. Please start the sign-in again.");
		}
	}

	if (status == QByteArrayLiteral("Failed") && message.isEmpty()){
		message = QStringLiteral("The second factor could not be checked. Please start the sign-in again.");
	}

	response.status = status;
	if (!message.isEmpty()){
		response.message = message;
	}

	return false;
}


sdl::V1_0::imtauth::CAuthorizationPayload CAuthorizationControllerComp::AuthorizeWithPassword(
			const istd::TNullableValue<sdl::V1_0::imtauth::CAuthorizationInput>& inputArgument,
			const imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Component 'UserCollection' was not set", "CAuthorizationControllerComp");
		return sdl::V1_0::imtauth::CAuthorizationPayload();
	}

	if (!inputArgument.has_value()){
		errorMessage = QStringLiteral("The input is required");
		return sdl::V1_0::imtauth::CAuthorizationPayload();
	}

	const QByteArray languageId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetLanguageId() : QByteArray();
	if (!IsSystemUseNotificationAccepted(inputArgument->systemUseNotificationAccepted, languageId, errorMessage)){
		return sdl::V1_0::imtauth::CAuthorizationPayload();
	}

	QByteArray login;
	if (inputArgument->login){
		login = inputArgument->login->toUtf8();
	}

	QByteArray productId;
	if (inputArgument->productId){
		productId = *inputArgument->productId;
	}

	QByteArray password;
	if (inputArgument->password){
		password = inputArgument->password->toUtf8();
	}

	// The login, or the e-mail of the account
	const QByteArray enteredName = login;

	const QByteArray userObjectId = FindSignInUser(enteredName);
	imtauth::CUserInfo* userInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!userObjectId.isEmpty() && m_userCollectionCompPtr->GetObjectData(userObjectId, dataPtr)){
		userInfoPtr = dynamic_cast<imtauth::CUserInfo*>(dataPtr.GetPtr());
	}

	qint64 remainingLockoutSecs = 0;
	if (userInfoPtr == nullptr){
		if (IsAccountLocked(enteredName, &remainingLockoutSecs)){
			return CreateAccountLockedResponse(enteredName, remainingLockoutSecs, errorMessage, languageId);
		}

		return CreateUnknownUserResponse(enteredName, password, errorMessage, languageId);
	}

	// The lockout and the credentials count for the account, however it was named
	login = userInfoPtr->GetId();

	if (IsAccountLocked(login, &remainingLockoutSecs)){
		return CreateAccountLockedResponse(login, remainingLockoutSecs, errorMessage, languageId);
	}

	QByteArray activeSystemId;
	const bool ok = CheckUserCredential(*userInfoPtr, login, password, activeSystemId);

	if (!ok){
		return CreateFailedAttemptResponse(login, errorMessage, languageId, false, enteredName);
	}

	// Checked after the credentials, so a wrong password cannot be used to probe account states.
	if (!userInfoPtr->IsEnabled()){
		RegisterAccessAttempt(login, true);

		return CreateAccountDisabledResponse(login);
	}

	// The organization of the user signs in with its provider only. The superuser keeps the password, so an outage
	// of the provider cannot lock the administration of the server out. Checked after the password, as the states above.
	if (m_externalLoginControllerCompPtr.IsValid() && !userInfoPtr->IsAdmin()){
		// The stored e-mail and an entered name that looks like one: either can name the organization
		imtauth::IExternalLoginController::ProviderInfo requiredProvider = m_externalLoginControllerCompPtr->GetRequiredProviderForEmail(userInfoPtr->GetMail());
		if (requiredProvider.id.isEmpty() && enteredName.contains('@')){
			requiredProvider = m_externalLoginControllerCompPtr->GetRequiredProviderForEmail(QString::fromUtf8(enteredName));
		}

		if (!requiredProvider.id.isEmpty()){
			RegisterAccessAttempt(login, true);
			imtauth::ReportSecurityEvent(
						m_securityAuditLogCompPtr.GetPtr(),
						imtauth::SecurityAuditEvents::s_signInDenied,
						imtauth::ISecurityAuditLog::O_FAILURE,
						login,
						login,
						QStringLiteral("Password sign-in refused, the organization signs in with '%1'").arg(QString::fromUtf8(requiredProvider.id)),
						productId);

			// Reported through the payload: a non-empty errorMessage would make the handler drop it
			sdl::V1_0::imtauth::CExternalLoginProvider provider;
			provider.id = requiredProvider.id;
			provider.name = requiredProvider.name;
			provider.providerType = requiredProvider.type;

			sdl::V1_0::imtauth::CAuthorizationPayload payload;
			payload.username = login;
			payload.externalProviderRequired = provider;

			return payload;
		}
	}

	// A password that must be changed gives no session, so no code is asked for and used up here: the password change
	// needs it. The attempt does not count as successful, because the second factor is not checked.
	int expiresInDays = -1;
	sdl::V1_0::imtauth::CAuthorizationPayload lifetimePayload;
	if (!CheckPasswordLifetime(*userInfoPtr, activeSystemId, productId, languageId, expiresInDays, lifetimePayload, errorMessage)){
		return lifetimePayload;
	}

	// The second factor comes before the attempt counts as successful: a wrong code is a failed attempt
	QByteArray mfaCode;
	if (inputArgument->mfaCode){
		mfaCode = inputArgument->mfaCode->toUtf8();
	}

	sdl::V1_0::imtauth::CAuthorizationPayload mfaPayload;
	if (!CheckSecondFactor(userObjectId, *userInfoPtr, login, mfaCode, languageId, mfaPayload, errorMessage)){
		return mfaPayload;
	}

	RegisterAccessAttempt(login, true);

	return CreatePasswordSignInResponse(*userInfoPtr, activeSystemId, productId, expiresInDays, errorMessage);
}


sdl::V1_0::imtauth::CLogoutPayload CAuthorizationControllerComp::OnLogout(
			const sdl::V1_0::imtauth::CLogoutGqlRequest& logoutRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CLogoutPayload response;
	const imtgql::IGqlContext* gqlContextPtr = logoutRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		errorMessage = QStringLiteral("Unable to logout user. Error: GraphQL context is invalid");
		SendErrorMessage(0, errorMessage, "CAuthorizationControllerComp");
		return response;
	}

	QByteArray accessToken = gqlContextPtr->GetToken();
	if (m_jwtSessionControllerCompPtr.IsValid()){
		QByteArray sessionId = m_jwtSessionControllerCompPtr->GetSessionFromJwt(accessToken);
		if (!m_jwtSessionControllerCompPtr->RemoveSession(sessionId)){
			response.ok = false;
			return response;
		}

		// A session opened with an external account also ends at its provider, when the browser opens this URL
		if (m_externalLoginControllerCompPtr.IsValid() && !sessionId.isEmpty()){
			const QString logoutUrl = m_externalLoginControllerCompPtr->EndSession(sessionId);
			if (!logoutUrl.isEmpty()){
				response.logoutUrl = logoutUrl;
			}
		}
	}

	// The login, as in the sign-in event; the user object ID only if the context has no user
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
	const QByteArray auditUserId = (userInfoPtr != nullptr && !userInfoPtr->GetId().isEmpty()) ? userInfoPtr->GetId() : gqlContextPtr->GetUserId();
	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_signOut,
				imtauth::ISecurityAuditLog::O_SUCCESS,
				auditUserId,
				auditUserId,
				QString(),
				gqlContextPtr->GetProductId(),
				imtauth::ISecurityAuditLog::S_DEFAULT,
				gqlContextPtr->GetTenantId());

	response.ok = true;

	return response;
}


sdl::V1_0::imtauth::CPermissionList CAuthorizationControllerComp::OnGetPermissions(
			const sdl::V1_0::imtauth::CGetPermissionsGqlRequest& getPermissionsRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CPermissionList response;
	response.permissions.emplace();

	if (!m_userCollectionCompPtr.IsValid()){
		Q_ASSERT_X(false, "Component 'UserCollection' was not set", "CAuthorizationControllerComp");
		return response;
	}

	istd::TNullableValue<sdl::V1_0::imtauth::CTokenInput> arguments = getPermissionsRequest.GetRequestedArguments().input;
	if (!arguments.HasValue()){
		SendWarningMessage(0, "GetPermissions called without input arguments", "imtauthgql::CAuthorizationControllerComp");
		return response;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();

	QByteArray token;
	if (arguments->accessToken.HasValue()){
		token = *arguments->accessToken;
	}
	if (token.isEmpty() && gqlContextPtr != nullptr){
		token = gqlContextPtr->GetToken();
	}

	QByteArray userId;
	QByteArray tenantId;
	QByteArray tokenId;
	QByteArrayList tokenScopes;
	bool isPat = false;

	const QByteArray patPrefix = m_patPrefixAttrPtr.IsValid() ? *m_patPrefixAttrPtr : QByteArrayLiteral("imt_pat_");
	if (!patPrefix.isEmpty() && token.size() > patPrefix.size() && token.startsWith(patPrefix)){
		isPat = true;
		if (!m_personalAccessTokenManagerCompPtr.IsValid() ||
			!m_personalAccessTokenManagerCompPtr->ValidateToken(token, userId, tokenId, tokenScopes, nullptr, nullptr, nullptr, &tenantId)){
			SendWarningMessage(0, "GetPermissions called with invalid or expired personal access token", "imtauthgql::CAuthorizationControllerComp");
			return response;
		}

		m_personalAccessTokenManagerCompPtr->UpdateLastUsedAt(tokenId);
	}
	else if (m_jwtSessionControllerCompPtr.IsValid() && m_jwtSessionControllerCompPtr->ValidateJwt(token) == imtauth::IJwtSessionController::JS_OK){
		userId = m_jwtSessionControllerCompPtr->GetUserFromJwt(token);
		tenantId = m_jwtSessionControllerCompPtr->GetTenantFromJwt(token);
	}

	if (userId.isEmpty()){
		SendWarningMessage(0, "GetPermissions called with invalid or expired token", "imtauthgql::CAuthorizationControllerComp");
		return response;
	}

	QByteArray productId;
	if (gqlContextPtr != nullptr){
		productId = gqlContextPtr->GetProductId();
	}
	if (isPat){
		imtauth::IPersonalAccessTokenSharedPtr tokenPtr = m_personalAccessTokenManagerCompPtr->GetToken(tokenId);
		if (!tokenPtr.IsValid()){
			SendWarningMessage(0, "GetPermissions cannot resolve personal access token", "imtauthgql::CAuthorizationControllerComp");
			return response;
		}

		const QByteArray tokenProductId = tokenPtr->GetProductId();
		if (!tokenProductId.isEmpty()){
			if (!productId.isEmpty() && productId != tokenProductId){
				SendWarningMessage(0, "GetPermissions called with personal access token for a different product", "imtauthgql::CAuthorizationControllerComp");
				return response;
			}
			productId = tokenProductId;
		}
	}

	const imtauth::IUserInfo* userInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userCollectionCompPtr->GetObjectData(userId, dataPtr)){
		userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr){
		SendWarningMessage(0, "GetPermissions cannot resolve user for provided token", "imtauthgql::CAuthorizationControllerComp");
		return response;
	}

	QByteArrayList tenantPermissions;
	bool isTenantOwner = false;
	if (!tenantId.isEmpty()){
		if (!m_tenantManagerCompPtr.IsValid()){
			SendWarningMessage(0, "GetPermissions cannot resolve organization for provided token", "imtauthgql::CAuthorizationControllerComp");
			return response;
		}

		bool isTenantRead = false;
		imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId, &isTenantRead);
		if (!isTenantRead || !tenantPtr.IsValid()){
			SendWarningMessage(0, "GetPermissions cannot read organization for provided token", "imtauthgql::CAuthorizationControllerComp");
			return response;
		}
		if (!tenantPtr->IsActive()){
			SendWarningMessage(0, "GetPermissions called with token for inactive organization", "imtauthgql::CAuthorizationControllerComp");
			return response;
		}

		tenantPermissions = tenantPtr->GetTenantPermissions();
		isTenantOwner = tenantPtr->GetOwnerId() == userId;
		bool hasOrganizationAccess = isTenantOwner || tenantPtr->GetCreatorId() == userId || !m_tenantMembershipManagerCompPtr.IsValid();
		if (!hasOrganizationAccess && m_tenantMembershipManagerCompPtr.IsValid()){
			bool isMembershipRead = false;
			imtauth::ITenantMembershipUniquePtr membershipPtr = m_tenantMembershipManagerCompPtr->FindMembership(userId, tenantId, &isMembershipRead);
			if (!isMembershipRead){
				SendWarningMessage(0, "GetPermissions cannot read organization membership for provided token", "imtauthgql::CAuthorizationControllerComp");
				return response;
			}
			hasOrganizationAccess = membershipPtr.IsValid() && membershipPtr->IsActive();
		}
		if (!hasOrganizationAccess){
			// A user who selected this organization through a contract is not a member.
			// Only return the current contract allocation, never the organization's roles.
			// Require the authorization context to correspond to this exact session.
			if (!isPat && !productId.isEmpty() && gqlContextPtr != nullptr &&
						gqlContextPtr->GetToken() == token &&
						gqlContextPtr->GetUserId() == userId &&
						gqlContextPtr->GetTenantId() == tenantId &&
						imtauth::GetJwtProductId(token) == productId &&
						m_delegatedAccessCompPtr.IsValid()){
				bool areDelegationsRead = false;
				QByteArrayList delegatedPermissions = m_delegatedAccessCompPtr->GetDelegatedPermissions(
							userId, tenantId, productId, &areDelegationsRead);
				if (areDelegationsRead && !delegatedPermissions.isEmpty()){
					const QSet<QByteArray> tenantSet(tenantPermissions.begin(), tenantPermissions.end());
					delegatedPermissions.removeIf([&tenantSet](const QByteArray& permissionId){
						return !tenantSet.contains(permissionId);
					});
					std::sort(delegatedPermissions.begin(), delegatedPermissions.end());
					response.permissions.Emplace().FromList(delegatedPermissions);
					return response;
				}
			}

			SendWarningMessage(0, "GetPermissions called with token for an organization not open to its user", "imtauthgql::CAuthorizationControllerComp");
			return response;
		}
	}

	const imtauth::IUserInfo::FeatureIds organizationAccessPermissions = (!isPat && gqlContextPtr != nullptr)
				? imtgql::CollectOrganizationAccessPermissions(*gqlContextPtr, userId)
				: imtauth::IUserInfo::FeatureIds();

	// Empty tenantId means global (non-tenant) scope.
	if (tenantId.isEmpty()){
		QByteArrayList globalPermissions = CalculateGlobalPermissions(*userInfoPtr, userId, productId);
		if (isPat){
			globalPermissions.removeIf([&tokenScopes](const QByteArray& permission){
				return !imtauth::HasPermission(tokenScopes, permission, false);
			});
		}
		for (const QByteArray& permission : organizationAccessPermissions){
			if (!globalPermissions.contains(permission)){
				globalPermissions.append(permission);
			}
		}
		response.permissions.Emplace().FromList(globalPermissions);
		return response;
	}

	QByteArrayList permissions = CalculateTenantPermissions(
				userId,
				*userInfoPtr,
				tenantId,
				productId,
				tenantPermissions,
				isTenantOwner,
				m_delegatedAccessCompPtr.IsValid() ? m_delegatedAccessCompPtr.GetPtr() : nullptr);
	if (isPat){
		permissions.removeIf([&tokenScopes](const QByteArray& permission){
			return !imtauth::HasPermission(tokenScopes, permission, false);
		});
	}

	permissions += organizationAccessPermissions;
	permissions = QSet<QByteArray>(permissions.begin(), permissions.end()).values();
	std::sort(permissions.begin(), permissions.end());
	response.permissions.Emplace().FromList(permissions);

	return response;
}


sdl::V1_0::imtauth::CExternalLoginProviderList CAuthorizationControllerComp::OnGetExternalLoginProviders(
			const sdl::V1_0::imtauth::CGetExternalLoginProvidersGqlRequest& /*getExternalLoginProvidersRequest*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	QList<sdl::V1_0::imtauth::CExternalLoginProvider> providers;

	if (m_externalLoginControllerCompPtr.IsValid()){
		const imtauth::IExternalLoginController::Providers providerInfos = m_externalLoginControllerCompPtr->GetProviders();
		for (const imtauth::IExternalLoginController::ProviderInfo& providerInfo : providerInfos){
			sdl::V1_0::imtauth::CExternalLoginProvider provider;
			provider.id = providerInfo.id;
			provider.name = providerInfo.name;
			provider.providerType = providerInfo.type;

			providers.append(provider);
		}
	}

	sdl::V1_0::imtauth::CExternalLoginProviderList response;
	response.providers.Emplace().FromList(providers);

	return response;
}


sdl::V1_0::imtauth::CFindExternalLoginProviderPayload CAuthorizationControllerComp::OnFindExternalLoginProvider(
			const sdl::V1_0::imtauth::CFindExternalLoginProviderGqlRequest& findExternalLoginProviderRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CFindExternalLoginProviderPayload response;
	response.passwordSignInDisabled = false;

	const istd::TNullableValue<sdl::V1_0::imtauth::CFindExternalLoginProviderInput> input = findExternalLoginProviderRequest.GetRequestedArguments().input;
	if (!m_externalLoginControllerCompPtr.IsValid() || !input.HasValue() || !input->email.HasValue()){
		return response;
	}

	// The answer depends on the domain only, never on the account: it tells nothing about the users
	const imtauth::IExternalLoginController::ProviderInfo providerInfo = m_externalLoginControllerCompPtr->FindProviderForEmail(*input->email);
	if (!providerInfo.id.isEmpty()){
		sdl::V1_0::imtauth::CExternalLoginProvider provider;
		provider.id = providerInfo.id;
		provider.name = providerInfo.name;
		provider.providerType = providerInfo.type;
		response.provider = provider;
	}

	response.passwordSignInDisabled = !m_externalLoginControllerCompPtr->GetRequiredProviderForEmail(*input->email).id.isEmpty();

	return response;
}


sdl::V1_0::imtauth::CSystemUseNotification CAuthorizationControllerComp::OnGetSystemUseNotification(
			const sdl::V1_0::imtauth::CGetSystemUseNotificationGqlRequest& /*getSystemUseNotificationRequest*/,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	// Public: it is shown before anybody signs in
	sdl::V1_0::imtauth::CSystemUseNotification response;
	const QString text = GetSystemUseNotificationText();
	response.enabled = !text.isEmpty();
	response.text = text;
	response.acknowledgmentRequired = IsSystemUseNotificationAcknowledgmentRequired();

	return response;
}


sdl::V1_0::imtauth::CExternalIdentityList CAuthorizationControllerComp::OnGetExternalIdentities(
			const sdl::V1_0::imtauth::CGetExternalIdentitiesGqlRequest& /*getExternalIdentitiesRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CExternalIdentityList response;

	const QByteArray userId = GetSessionUserId(gqlRequest);
	if (userId.isEmpty()){
		errorMessage = QStringLiteral("The linked accounts are only available for a signed-in user");

		return response;
	}

	QList<sdl::V1_0::imtauth::CExternalIdentity> identities;
	if (m_externalLoginControllerCompPtr.IsValid()){
		QMap<QByteArray, imtauth::IExternalLoginController::ProviderInfo> providerInfos;
		for (const imtauth::IExternalLoginController::ProviderInfo& providerInfo : m_externalLoginControllerCompPtr->GetProviders()){
			providerInfos.insert(providerInfo.id, providerInfo);
		}

		const imtauth::IExternalLoginController::LinkedAccounts accounts = m_externalLoginControllerCompPtr->GetLinkedAccounts(userId);
		for (const imtauth::IExternalLoginController::LinkedAccount& account : accounts){
			const imtauth::IExternalLoginController::ProviderInfo providerInfo = providerInfos.value(account.providerId);

			sdl::V1_0::imtauth::CExternalIdentity identity;
			identity.providerId = account.providerId;
			identity.providerName = providerInfo.name.isEmpty() ? QString::fromUtf8(account.providerId) : providerInfo.name;
			identity.providerType = providerInfo.type;
			identity.email = account.email;
			identity.linkedAt = account.linkedAt.toString(Qt::ISODate);
			identity.lastSignInAt = account.lastSignInAt.toString(Qt::ISODate);

			identities.append(identity);
		}
	}

	response.identities.Emplace().FromList(identities);

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userCollectionCompPtr.IsValid() && m_userCollectionCompPtr->GetObjectData(userId, dataPtr)){
		const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
		response.hasPassword = (userInfoPtr != nullptr) && !userInfoPtr->GetSystemInfos().isEmpty();
	}

	return response;
}


sdl::V1_0::imtauth::CBeginExternalLoginPayload CAuthorizationControllerComp::OnBeginExternalLogin(
			const sdl::V1_0::imtauth::CBeginExternalLoginGqlRequest& beginExternalLoginRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CBeginExternalLoginPayload response;

	if (!m_externalLoginControllerCompPtr.IsValid()){
		response.message = QStringLiteral("Sign-in with external accounts is not configured");

		return response;
	}

	const istd::TNullableValue<sdl::V1_0::imtauth::CBeginExternalLoginInput> input = beginExternalLoginRequest.GetRequestedArguments().input;
	if (!input.HasValue() || !input->providerId.HasValue()){
		response.message = QStringLiteral("No sign-in provider is given");

		return response;
	}

	const QByteArray productId = input->productId.HasValue() ? *input->productId : QByteArray();

	const bool isLink = input->link.HasValue() && *input->link;
	const QByteArray languageId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetLanguageId() : QByteArray();
	QString notificationError;
	// Linking an account happens in a session, after the notification was accepted at the sign-in
	if (!isLink && !IsSystemUseNotificationAccepted(input->systemUseNotificationAccepted, languageId, notificationError)){
		response.message = notificationError;

		return response;
	}

	QByteArray linkUserId;
	if (isLink){
		linkUserId = GetSessionUserId(gqlRequest);
		if (linkUserId.isEmpty()){
			response.message = QStringLiteral("Sign in before linking an external account");

			return response;
		}
	}

	QByteArray loginId;
	QString authorizationUrl;
	QString beginErrorMessage;
	if (!m_externalLoginControllerCompPtr->BeginLogin(*input->providerId, productId, linkUserId, loginId, authorizationUrl, beginErrorMessage)){
		response.message = beginErrorMessage;

		return response;
	}

	response.loginId = loginId;
	response.authorizationUrl = authorizationUrl;

	return response;
}


sdl::V1_0::imtauth::CExternalLoginPayload CAuthorizationControllerComp::OnCompleteExternalLogin(
			const sdl::V1_0::imtauth::CCompleteExternalLoginGqlRequest& completeExternalLoginRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CExternalLoginPayload response;

	const istd::TNullableValue<sdl::V1_0::imtauth::CExternalLoginInput> input = completeExternalLoginRequest.GetRequestedArguments().input;
	if (!m_externalLoginControllerCompPtr.IsValid() || !input.HasValue() || !input->loginId.HasValue()){
		response.status = QByteArrayLiteral("Failed");
		response.message = QStringLiteral("Sign-in with external accounts is not configured");

		return response;
	}

	const imtauth::IExternalLoginController::LoginResult result = m_externalLoginControllerCompPtr->TakeLoginResult(*input->loginId);

	// The OAuth sign-in page sends the cookie of its browser: someone who only knows the page of the request must not
	// finish the sign-in another person made at the provider
	if (input->browserKey.HasValue() && result.status == imtauth::IExternalLoginController::LS_SIGNED_IN &&
				!imtauth::ExternalHttp::IsBrowserKeyOf(input->browserKey->toUtf8(), result.browserKeyHash)){
		imtauth::ReportSecurityEvent(
					m_securityAuditLogCompPtr.GetPtr(),
					imtauth::SecurityAuditEvents::s_signInDenied,
					imtauth::ISecurityAuditLog::O_FAILURE,
					result.userId,
					result.userId,
					QStringLiteral("External sign-in refused, it was finished in another browser"),
					result.productId);

		response.status = QByteArrayLiteral("Failed");
		response.message = QStringLiteral("The sign-in was made in another browser. Start the sign-in again in this browser.");

		return response;
	}

	switch (result.status){
	case imtauth::IExternalLoginController::LS_PENDING:
		response.status = QByteArrayLiteral("Pending");
		return response;

	case imtauth::IExternalLoginController::LS_LINKED:
		response.status = QByteArrayLiteral("Linked");
		return response;

	case imtauth::IExternalLoginController::LS_FAILED:
		response.status = QByteArrayLiteral("Failed");
		response.message = result.message;
		return response;

	case imtauth::IExternalLoginController::LS_SIGNED_IN:
		break;

	default:
		response.status = QByteArrayLiteral("Failed");
		response.message = QStringLiteral("The sign-in request has expired. Please start the sign-in again.");
		return response;
	}

	imtauth::CUserInfo* userInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_userCollectionCompPtr.IsValid() && m_userCollectionCompPtr->GetObjectData(result.userId, dataPtr)){
		userInfoPtr = dynamic_cast<imtauth::CUserInfo*>(dataPtr.GetPtr());
	}

	response.status = QByteArrayLiteral("Failed");

	if (userInfoPtr == nullptr){
		response.message = QStringLiteral("The user does not exist.");

		return response;
	}

	if (!userInfoPtr->IsEnabled()){
		response.message = QStringLiteral("This account has been deactivated. Please contact your administrator.");

		return response;
	}

	const QByteArray mfaCode = input->mfaCode.HasValue() ? input->mfaCode->toUtf8() : QByteArray();
	if (!CheckExternalSecondFactor(*input->loginId, result, *userInfoPtr, mfaCode, response)){
		return response;
	}

	QString sessionErrorMessage;
	sdl::V1_0::imtauth::CAuthorizationPayload authorization = CreateAuthorizationSuccessfulResponse(*userInfoPtr, QByteArray(), result.productId, sessionErrorMessage);
	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_signIn,
				sessionErrorMessage.isEmpty() ? imtauth::ISecurityAuditLog::O_SUCCESS : imtauth::ISecurityAuditLog::O_FAILURE,
				userInfoPtr->GetId(),
				userInfoPtr->GetId(),
				sessionErrorMessage.isEmpty() ? QStringLiteral("External identity provider") : sessionErrorMessage,
				result.productId);
	if (!sessionErrorMessage.isEmpty()){
		response.message = sessionErrorMessage;

		return response;
	}

	// Remembered for the sign-out at the provider and for its back-channel logout
	if (m_jwtSessionControllerCompPtr.IsValid() && authorization.token.HasValue()){
		const QByteArray sessionId = m_jwtSessionControllerCompPtr->GetSessionFromJwt(*authorization.token);
		if (!sessionId.isEmpty()){
			m_externalLoginControllerCompPtr->RegisterSession(sessionId, result, QDateTime());
		}
	}

	response.status = QByteArrayLiteral("SignedIn");
	response.authorization = authorization;

	return response;
}


sdl::V1_0::imtauth::CExternalLoginCallbackPayload CAuthorizationControllerComp::OnHandleExternalLoginCallback(
			const sdl::V1_0::imtauth::CHandleExternalLoginCallbackGqlRequest& handleExternalLoginCallbackRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CExternalLoginCallbackPayload response;
	response.ok = false;

	const istd::TNullableValue<sdl::V1_0::imtauth::CExternalLoginCallbackInput> input = handleExternalLoginCallbackRequest.GetRequestedArguments().input;
	if (!m_externalLoginControllerCompPtr.IsValid() || !input.HasValue() || !input->state.HasValue()){
		response.message = QStringLiteral("Sign-in with external accounts is not configured");

		return response;
	}

	const QByteArray code = input->code.HasValue() ? input->code->toUtf8() : QByteArray();
	const QString providerError = input->error.HasValue() ? *input->error : QString();

	QString message;
	QByteArray browserKey;
	response.ok = m_externalLoginControllerCompPtr->HandleCallback(*input->state, code, providerError, message, browserKey);
	response.message = message;
	if (!browserKey.isEmpty()){
		response.browserKey = QString::fromLatin1(browserKey);
	}

	return response;
}


sdl::V1_0::imtauth::CUnlinkExternalIdentityPayload CAuthorizationControllerComp::OnUnlinkExternalIdentity(
			const sdl::V1_0::imtauth::CUnlinkExternalIdentityGqlRequest& unlinkExternalIdentityRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CUnlinkExternalIdentityPayload response;
	response.ok = false;

	const QByteArray userId = GetSessionUserId(gqlRequest);
	if (userId.isEmpty()){
		errorMessage = QStringLiteral("The linked accounts are only available for a signed-in user");

		return response;
	}

	const istd::TNullableValue<sdl::V1_0::imtauth::CUnlinkExternalIdentityInput> input = unlinkExternalIdentityRequest.GetRequestedArguments().input;
	if (!m_externalLoginControllerCompPtr.IsValid() || !input.HasValue() || !input->providerId.HasValue()){
		response.message = QStringLiteral("No linked account is given");

		return response;
	}

	QString unlinkErrorMessage;
	response.ok = m_externalLoginControllerCompPtr->UnlinkAccount(userId, *input->providerId, unlinkErrorMessage);
	response.message = unlinkErrorMessage;

	return response;
}


sdl::V1_0::imtauth::CMfaStatusPayload CAuthorizationControllerComp::OnGetMfaStatus(
			const sdl::V1_0::imtauth::CGetMfaStatusGqlRequest& /*getMfaStatusRequest*/,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CMfaStatusPayload response;
	response.enrolled = false;
	response.required = false;

	const QByteArray userObjectId = GetSessionUserId(gqlRequest);
	if (userObjectId.isEmpty()){
		errorMessage = QStringLiteral("The second factor is only available for a signed-in user");
		return response;
	}

	if (!m_mfaManagerCompPtr.IsValid() || !m_userCollectionCompPtr.IsValid()){
		return response;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	const imtauth::IUserInfo* userInfoPtr = nullptr;
	if (m_userCollectionCompPtr->GetObjectData(userObjectId, dataPtr)){
		userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unknown user");
		return response;
	}

	const imtauth::IMfaManager::Status status = m_mfaManagerCompPtr->GetStatus(userObjectId, *userInfoPtr);
	if (!status.isRead){
		errorMessage = QStringLiteral("The second factor cannot be read at the moment");

		return sdl::V1_0::imtauth::CMfaStatusPayload();
	}

	response.enrolled = status.isEnrolled;
	response.required = status.isRequired;
	response.recoveryCodesLeft = status.recoveryCodesLeft;
	if (status.enrolledAt.isValid()){
		response.enrolledAt = status.enrolledAt.toUTC().toString(Qt::ISODate);
	}

	return response;
}


sdl::V1_0::imtauth::CSpaceAccessPayload CAuthorizationControllerComp::OnGetSpaceAccess(
			const sdl::V1_0::imtauth::CGetSpaceAccessGqlRequest& getSpaceAccessRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CSpaceAccessPayload response;
	response.hasAccess = false;

	const istd::TNullableValue<sdl::V1_0::imtauth::CGetSpaceAccessInput> input = getSpaceAccessRequest.GetRequestedArguments().input;
	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	if (!input.HasValue() || !input->tenantId.HasValue() || !input->tenantType.HasValue() || !imtbase::TenantTypeFromString(*input->tenantType, tenantType)){
		errorMessage = QStringLiteral("The space is required: tenantId and tenantType (Organization or User)");

		return response;
	}

	SpaceAccess access;
	if (!GetSpaceAccess(gqlRequest, *input->tenantId, tenantType, access)){
		errorMessage = QStringLiteral("The access to the space could not be read");

		return response;
	}

	response.hasAccess = access.hasAccess;
	response.permissions.Emplace().FromList(access.permissions);
	response.organizationPermissions.Emplace().FromList(access.organizationPermissions);
	response.tenantPermissions.Emplace().FromList(access.tenantPermissions);
	if (!access.errorMessage.isEmpty()){
		response.errorMessage = access.errorMessage;
	}

	return response;
}


sdl::V1_0::imtauth::CMfaEnrollmentPayload CAuthorizationControllerComp::OnBeginMfaEnrollment(
			const sdl::V1_0::imtauth::CBeginMfaEnrollmentGqlRequest& beginMfaEnrollmentRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CMfaEnrollmentPayload response;
	response.ok = false;

	QByteArray userObjectId;
	imtbase::IObjectCollection::DataPtr userDataPtr;
	QByteArray login;
	QByteArray code;
	QString message;
	if (!AuthenticateForMfa(beginMfaEnrollmentRequest.GetRequestedArguments().input, userObjectId, userDataPtr, login, code, message)){
		response.message = message;
		return response;
	}

	// The password alone opens the setup only where the sign-in waits for it; otherwise a stolen password
	// would bind the account to the app of an attacker
	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(userDataPtr.GetPtr());
	const bool isRequired = userInfoPtr != nullptr && m_mfaManagerCompPtr->IsRequired(*userInfoPtr);
	if (!isRequired && GetSessionUserId(gqlRequest) != userObjectId){
		response.message = QStringLiteral("Sign in first to set up an optional second factor");
		return response;
	}

	QByteArray secretBase32;
	QString otpAuthUri;
	if (!m_mfaManagerCompPtr->BeginEnrollment(userObjectId, QString::fromUtf8(login), secretBase32, otpAuthUri, message)){
		response.message = message;
		return response;
	}

	response.ok = true;
	response.secret = QString::fromLatin1(secretBase32);
	response.otpAuthUri = otpAuthUri;

	return response;
}


sdl::V1_0::imtauth::CMfaRecoveryCodesPayload CAuthorizationControllerComp::OnCompleteMfaEnrollment(
			const sdl::V1_0::imtauth::CCompleteMfaEnrollmentGqlRequest& completeMfaEnrollmentRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CMfaRecoveryCodesPayload response;
	response.ok = false;

	QByteArray userObjectId;
	imtbase::IObjectCollection::DataPtr userDataPtr;
	QByteArray login;
	QByteArray code;
	QString message;
	if (!AuthenticateForMfa(completeMfaEnrollmentRequest.GetRequestedArguments().input, userObjectId, userDataPtr, login, code, message)){
		response.message = message;
		return response;
	}

	QByteArrayList recoveryCodes;
	const imtauth::IMfaManager::EnrollmentResult result = m_mfaManagerCompPtr->CompleteEnrollment(userObjectId, code, recoveryCodes, message);
	if (result != imtauth::IMfaManager::ER_COMPLETED){
		// Only a wrong code is a failed attempt; a missing enrollment or a storage error is not
		if (result == imtauth::IMfaManager::ER_REJECTED){
			ReportWrongSecondFactorCode(login);
		}

		response.message = message;
		return response;
	}

	SendInfoMessage(0, QStringLiteral("A second factor was set up for '%1'").arg(QString::fromUtf8(login)), "CAuthorizationControllerComp");
	imtauth::ReportSecurityEvent(m_securityAuditLogCompPtr.GetPtr(), imtauth::SecurityAuditEvents::s_secondFactorEnrolled, imtauth::ISecurityAuditLog::O_SUCCESS, login, login);

	QList<QString> codes;
	for (const QByteArray& recoveryCode : std::as_const(recoveryCodes)){
		codes.append(QString::fromLatin1(recoveryCode));
	}

	response.ok = true;
	response.recoveryCodes.Emplace().FromList(codes);

	return response;
}


sdl::V1_0::imtauth::CMfaRecoveryCodesPayload CAuthorizationControllerComp::OnRegenerateMfaRecoveryCodes(
			const sdl::V1_0::imtauth::CRegenerateMfaRecoveryCodesGqlRequest& regenerateMfaRecoveryCodesRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CMfaRecoveryCodesPayload response;
	response.ok = false;

	QByteArray userObjectId;
	imtbase::IObjectCollection::DataPtr userDataPtr;
	QByteArray login;
	QByteArray code;
	QString message;
	if (!AuthenticateForMfa(regenerateMfaRecoveryCodesRequest.GetRequestedArguments().input, userObjectId, userDataPtr, login, code, message)){
		response.message = message;
		return response;
	}

	// The password alone must not replace the codes: the second factor is checked too
	const imtauth::IMfaManager::VerificationResult result = m_mfaManagerCompPtr->VerifyCode(userObjectId, code);
	if (result != imtauth::IMfaManager::VR_ACCEPTED && result != imtauth::IMfaManager::VR_RECOVERY_CODE_ACCEPTED){
		if (result == imtauth::IMfaManager::VR_REJECTED){
			ReportWrongSecondFactorCode(login);
		}

		response.message = QStringLiteral("The code is wrong or was already used");
		return response;
	}

	QByteArrayList recoveryCodes;
	if (!m_mfaManagerCompPtr->RegenerateRecoveryCodes(userObjectId, recoveryCodes, message)){
		response.message = message;
		return response;
	}

	imtauth::ReportSecurityEvent(m_securityAuditLogCompPtr.GetPtr(), imtauth::SecurityAuditEvents::s_recoveryCodesRenewed, imtauth::ISecurityAuditLog::O_SUCCESS, login, login);

	QList<QString> codes;
	for (const QByteArray& recoveryCode : std::as_const(recoveryCodes)){
		codes.append(QString::fromLatin1(recoveryCode));
	}

	response.ok = true;
	response.recoveryCodes.Emplace().FromList(codes);

	return response;
}


sdl::V1_0::imtauth::CMfaResultPayload CAuthorizationControllerComp::OnDisableMfa(
			const sdl::V1_0::imtauth::CDisableMfaGqlRequest& disableMfaRequest,
			const ::imtgql::CGqlRequest& /*gqlRequest*/,
			QString& /*errorMessage*/) const
{
	sdl::V1_0::imtauth::CMfaResultPayload response;
	response.ok = false;

	QByteArray userObjectId;
	imtbase::IObjectCollection::DataPtr userDataPtr;
	QByteArray login;
	QByteArray code;
	QString message;
	if (!AuthenticateForMfa(disableMfaRequest.GetRequestedArguments().input, userObjectId, userDataPtr, login, code, message)){
		response.message = message;
		return response;
	}

	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(userDataPtr.GetPtr());
	if (userInfoPtr != nullptr && m_mfaManagerCompPtr->IsRequired(*userInfoPtr)){
		response.message = QStringLiteral("A second factor is required for this account; it can be replaced by an administrator only");
		return response;
	}

	const imtauth::IMfaManager::VerificationResult result = m_mfaManagerCompPtr->VerifyCode(userObjectId, code);
	if (result != imtauth::IMfaManager::VR_ACCEPTED && result != imtauth::IMfaManager::VR_RECOVERY_CODE_ACCEPTED){
		if (result == imtauth::IMfaManager::VR_REJECTED){
			ReportWrongSecondFactorCode(login);
		}

		response.message = QStringLiteral("The code is wrong or was already used");
		return response;
	}

	if (!m_mfaManagerCompPtr->RemoveEnrollment(userObjectId, message)){
		response.message = message;
		return response;
	}

	SendInfoMessage(0, QStringLiteral("'%1' removed the own second factor").arg(QString::fromUtf8(login)), "CAuthorizationControllerComp");
	imtauth::ReportSecurityEvent(m_securityAuditLogCompPtr.GetPtr(), imtauth::SecurityAuditEvents::s_secondFactorRemoved, imtauth::ISecurityAuditLog::O_SUCCESS, login, login);
	response.ok = true;

	return response;
}


sdl::V1_0::imtauth::CMfaResultPayload CAuthorizationControllerComp::OnResetUserMfa(
			const sdl::V1_0::imtauth::CResetUserMfaGqlRequest& resetUserMfaRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::CMfaResultPayload response;
	response.ok = false;

	// Only a user of a session, never a personal access token, removes the second factor of another user.
	// The permission of the command is checked in CheckPermissions.
	const QByteArray sessionUserId = GetSessionUserId(gqlRequest);
	imtbase::IObjectCollection::DataPtr sessionUserDataPtr;
	if (!sessionUserId.isEmpty() && m_userCollectionCompPtr.IsValid()){
		m_userCollectionCompPtr->GetObjectData(sessionUserId, sessionUserDataPtr);
	}

	const imtauth::IUserInfo* sessionUserInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(sessionUserDataPtr.GetPtr());
	if (sessionUserInfoPtr == nullptr){
		errorMessage = QStringLiteral("The second factor of a user can only be reset in a session");
		return response;
	}

	// Without a configured permission and its checker only an administrator; the authority is taken from the
	// stored user, the user of the context is a copy that does not know it
	if (!IsResetPermissionConfigured() && !sessionUserInfoPtr->IsAdmin()){
		errorMessage = QStringLiteral("Only an administrator can reset the second factor of a user");
		return response;
	}

	const istd::TNullableValue<sdl::V1_0::imtauth::CResetUserMfaInput>& inputArgument = resetUserMfaRequest.GetRequestedArguments().input;
	if (!inputArgument.has_value() || !inputArgument->userId || inputArgument->userId->isEmpty()){
		errorMessage = QStringLiteral("The user is required");
		return response;
	}

	if (!m_mfaManagerCompPtr.IsValid()){
		response.message = QStringLiteral("The second factor is not available on this server");
		return response;
	}

	const QByteArray userObjectId = *inputArgument->userId;
	QString message;
	if (!m_mfaManagerCompPtr->RemoveEnrollment(userObjectId, message)){
		response.message = message;
		return response;
	}

	SendInfoMessage(0, QStringLiteral("The second factor of the user '%1' was reset by '%2'").arg(QString::fromUtf8(userObjectId), QString::fromUtf8(sessionUserInfoPtr->GetId())), "CAuthorizationControllerComp");

	// The event belongs to the organization of the request only if the user is a member of it.
	// Otherwise it would show up in the audit log of an organization the user has nothing to do with.
	QByteArray eventTenantId;
	const QByteArray contextTenantId = gqlRequest.GetRequestContext() != nullptr ? gqlRequest.GetRequestContext()->GetTenantId() : QByteArray();
	if (!contextTenantId.isEmpty() && m_tenantMembershipManagerCompPtr.IsValid() && m_tenantMembershipManagerCompPtr->IsMember(userObjectId, contextTenantId)){
		eventTenantId = contextTenantId;
	}

	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_secondFactorRemoved,
				imtauth::ISecurityAuditLog::O_SUCCESS,
				sessionUserInfoPtr->GetId(),
				userObjectId,
				QStringLiteral("Reset by an administrator"),
				QByteArray(),
				imtauth::ISecurityAuditLog::S_DEFAULT,
				eventTenantId);
	response.ok = true;

	return response;
}


QByteArray CAuthorizationControllerComp::GetSessionUserId(const imtgql::CGqlRequest& gqlRequest) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return QByteArray();
	}

	const QByteArray token = gqlContextPtr->GetToken();

	// A personal access token must not manage the sign-in methods of its owner.
	const QByteArray patPrefix = m_patPrefixAttrPtr.IsValid() ? *m_patPrefixAttrPtr : QByteArrayLiteral("imt_pat_");
	if (token.isEmpty() || (!patPrefix.isEmpty() && token.startsWith(patPrefix))){
		return QByteArray();
	}

	QByteArray userId = gqlContextPtr->GetUserId();
	if (userId.isEmpty() && m_jwtSessionControllerCompPtr.IsValid() && m_jwtSessionControllerCompPtr->ValidateJwt(token) == imtauth::IJwtSessionController::JS_OK){
		userId = m_jwtSessionControllerCompPtr->GetUserFromJwt(token);
	}

	return userId;
}


void CAuthorizationControllerComp::ReportWrongSecondFactorCode(const QByteArray& login) const
{
	imtauth::ReportSecurityEvent(
				m_securityAuditLogCompPtr.GetPtr(),
				imtauth::SecurityAuditEvents::s_secondFactorVerification,
				imtauth::ISecurityAuditLog::O_FAILURE,
				login,
				login,
				QStringLiteral("Wrong or used code of the second factor"));

	RegisterAccessAttempt(login, false);
}


bool CAuthorizationControllerComp::IsResetPermissionConfigured() const
{
	// Without a checker every configured permission would pass
	return m_commandPermissionsCompPtr.IsValid() && m_checkPermissionCompPtr.IsValid();
}


// reimplemented (imtservergql::CPermissibleGqlRequestHandlerComp)

bool CAuthorizationControllerComp::CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	// The sign-in and the operations on the own account are open; resetting another user needs the permission configured for it
	if (gqlRequest.GetCommandId() == sdl::V1_0::imtauth::CResetUserMfaGqlRequest::GetCommandId() && IsResetPermissionConfigured()){
		return BaseClass::CheckPermissions(gqlRequest, errorMessage);
	}

	return true;
}


} // namespace imtauthgql
