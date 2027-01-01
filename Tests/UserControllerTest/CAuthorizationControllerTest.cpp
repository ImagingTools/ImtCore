// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CAuthorizationControllerTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iprm/CEnableableParamComp.h>
#include <iprm/CTextParamComp.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollectionBase.h>
#include <imtbase/CObjectCollectionComp.h>
#include <imtauth/ExternalHttp.h>
#include <imtauth/IAccountLockoutController.h>
#include <imtauth/ICredentialController.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauth/IMfaManager.h>
#include <imtauthgql/CAuthorizationControllerComp.h>
#include <imtauthgql/imtauthgql.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Authorization.h>


namespace
{


/**
	Counts the attempts; the accounts are never locked.
*/
class CTestAccountLockoutControllerComp:
			public icomp::CComponentBase,
			virtual public imtauth::IAccountLockoutController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestAccountLockoutControllerComp);
		I_REGISTER_INTERFACE(imtauth::IAccountLockoutController);
	I_END_COMPONENT;

	// reimplemented (imtauth::IAccountLockoutController)
	virtual bool IsAccountLocked(const QByteArray& /*login*/, qint64* /*remainingLockoutSecsPtr*/ = nullptr) const override
	{
		return false;
	}

	virtual int GetRemainingAttempts(const QByteArray& /*login*/, qint64* /*lockoutDurationSecsPtr*/ = nullptr) const override
	{
		return -1;
	}

	virtual bool RegisterFailedAttempt(const QByteArray& /*login*/) override
	{
		++m_failedAttemptCount;

		return false;
	}

	virtual void RegisterSuccessfulAttempt(const QByteArray& /*login*/) override
	{
	}

	virtual bool UnlockAccount(const QByteArray& /*login*/) override
	{
		return true;
	}

	int m_failedAttemptCount = 0;
};


/**
	Only the password "Right_Pass_1" is right, for every login.
*/
class CTestCredentialControllerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ICredentialController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestCredentialControllerComp);
		I_REGISTER_INTERFACE(imtauth::ICredentialController);
	I_END_COMPONENT;

	// reimplemented (imtauth::ICredentialController)
	virtual bool CheckCredential(const QByteArray& /*login*/, const QByteArray& password) const override
	{
		return password == QByteArrayLiteral("Right_Pass_1");
	}
};


/**
	Starts every login and counts the started ones; hands out m_result for every login ID and keeps what is given back.
	The domain corp.example belongs to the provider "corp", which is the only way to sign in for it.
*/
class CTestExternalLoginControllerComp:
			public icomp::CComponentBase,
			virtual public imtauth::IExternalLoginController
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestExternalLoginControllerComp);
		I_REGISTER_INTERFACE(imtauth::IExternalLoginController);
	I_END_COMPONENT;

	// reimplemented (imtauth::IExternalLoginCallbackHandler)
	virtual bool HandleCallback(
				const QByteArray& /*state*/,
				const QByteArray& /*code*/,
				const QString& /*providerError*/,
				QString& /*message*/,
				QByteArray& browserKey) const override
	{
		browserKey.clear();

		return false;
	}

	// reimplemented (imtauth::IExternalLoginController)
	virtual Providers GetProviders() const override
	{
		return Providers();
	}

	virtual bool BeginLogin(
				const QByteArray& /*providerId*/,
				const QByteArray& /*productId*/,
				const QByteArray& /*linkUserId*/,
				const QByteArray& languageId,
				QByteArray& loginId,
				QString& authorizationUrl,
				QString& /*errorMessage*/) const override
	{
		++m_beginCount;
		m_beginLanguageId = languageId;

		loginId = QByteArrayLiteral("login-1");
		authorizationUrl = QStringLiteral("https://provider.example.com/authorize");

		return true;
	}

	virtual LoginResult TakeLoginResult(const QByteArray& loginId) const override
	{
		if (m_returnedResults.contains(loginId)){
			return m_returnedResults.take(loginId);
		}

		return m_result;
	}

	virtual LinkedAccounts GetLinkedAccounts(const QByteArray& /*userId*/) const override
	{
		return LinkedAccounts();
	}

	virtual bool UnlinkAccount(const QByteArray& /*userId*/, const QByteArray& /*providerId*/, QString& /*errorMessage*/) const override
	{
		return false;
	}

	virtual ProviderInfo FindProviderForEmail(const QString& email) const override
	{
		ProviderInfo retVal;
		if (email.trimmed().toLower().endsWith(QStringLiteral("@corp.example"))){
			retVal.id = QByteArrayLiteral("corp");
			retVal.name = QStringLiteral("Corp SSO");
			retVal.type = QByteArrayLiteral("Generic");
		}

		return retVal;
	}

	virtual ProviderInfo GetRequiredProviderForEmail(const QString& email) const override
	{
		return FindProviderForEmail(email);
	}

	virtual bool ReturnLoginResult(const QByteArray& loginId, const LoginResult& result) const override
	{
		if (result.secondFactorAttempts >= 5){
			return false;
		}

		m_returnedResults.insert(loginId, result);

		return true;
	}

	virtual bool RegisterSession(const QByteArray& sessionId, const LoginResult& /*result*/, const QDateTime& /*expiresAt*/) const override
	{
		m_registeredSessionIds.append(sessionId);

		return true;
	}

	virtual QString EndSession(const QByteArray& /*sessionId*/) const override
	{
		return QString();
	}

	virtual bool HandleBackchannelLogout(const QByteArray& /*logoutToken*/, QByteArrayList& sessionIds, QString& errorMessage) const override
	{
		sessionIds.clear();
		errorMessage = QStringLiteral("Not supported");

		return false;
	}

	virtual bool HandleFrontchannelLogout(
				const QByteArray& /*browserKey*/,
				const QString& /*issuer*/,
				const QString& /*providerSessionId*/,
				QByteArrayList& sessionIds,
				QString& errorMessage) const override
	{
		sessionIds.clear();
		errorMessage = QStringLiteral("Not supported");

		return false;
	}

	virtual AccountSyncResult SynchronizeAccounts() const override
	{
		return AccountSyncResult();
	}

	mutable int m_beginCount = 0;
	mutable QByteArray m_beginLanguageId;
	LoginResult m_result;
	mutable QMap<QByteArray, LoginResult> m_returnedResults;
	mutable QByteArrayList m_registeredSessionIds;
};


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
			*isReadPtr = true;
		}

		return m_enrolledUserIds.contains(userObjectId);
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
	int m_verifyCount = 0;
};


/**
	The controller with its request handlers callable from the test.
*/
class CTestAuthorizationControllerComp: public imtauthgql::CAuthorizationControllerComp
{
public:
	typedef imtauthgql::CAuthorizationControllerComp BaseClass;

	I_BEGIN_COMPONENT(CTestAuthorizationControllerComp);
	I_END_COMPONENT;

	using BaseClass::OnAuthorization;
	using BaseClass::OnUserToken;
	using BaseClass::OnGetSystemUseNotification;
	using BaseClass::OnBeginExternalLogin;
	using BaseClass::OnCompleteExternalLogin;
	using BaseClass::OnFindExternalLoginProvider;
	using BaseClass::CalculateGlobalPermissions;
};


class CTestSpaceAccessUserCollectionComp:
			public icomp::CComponentBase,
			public imtbase::CObjectCollectionBase
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestSpaceAccessUserCollectionComp);
		I_REGISTER_INTERFACE(imtbase::IObjectCollection);
		I_REGISTER_INTERFACE(imtbase::IObjectCollectionInfo);
		I_REGISTER_INTERFACE(imtbase::ICollectionInfo);
	I_END_COMPONENT;

protected:
	virtual istd::IChangeableUniquePtr CreateObjectInstance(const QByteArray& /*typeId*/) const override
	{
		return new imtauth::CIdentifiableUserInfo;
	}
};


class CTestTenantManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTenantManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantManager);
	I_END_COMPONENT;

	QByteArray m_tenantId = QByteArrayLiteral("organization");
	QByteArray m_ownerId;
	QByteArray m_creatorId;
	QByteArrayList m_tenantPermissions;
	bool m_isReadFailure = false;

	virtual QByteArrayList GetTenantIds() const override { return {m_tenantId}; }
	virtual imtauth::ITenantInfoUniquePtr GetTenant(const QByteArray& tenantId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isReadFailure;
		}
		if (m_isReadFailure || tenantId != m_tenantId){
			return imtauth::ITenantInfoUniquePtr();
		}

		imtauth::ITenantInfoUniquePtr tenantPtr(new imtauth::CIdentifiableTenantInfo);
		tenantPtr->SetTenantId(m_tenantId);
		tenantPtr->SetOwnerId(m_ownerId);
		tenantPtr->SetCreatorId(m_creatorId);
		tenantPtr->SetActive(true);
		tenantPtr->SetTenantPermissions(m_tenantPermissions);

		return tenantPtr;
	}
	virtual QByteArrayList GetOwnedOrCreatedTenantIds(const QByteArray& /*userId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual QByteArrayList GetChildTenantIds(const QByteArray& /*tenantId*/, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual QByteArrayList FindTenantIdsByName(const QString& /*tenantName*/) const override { return {}; }
	virtual QByteArrayList GetTenantPermissions(const QByteArray& tenantId) const override
	{
		return tenantId == m_tenantId ? m_tenantPermissions : QByteArrayList();
	}
	virtual QByteArray CreateTenant(
				const QString& /*tenantName*/,
				const QString& /*description*/ = QString(),
				const QByteArray& /*ownerId*/ = QByteArray(),
				const QByteArray& /*creatorId*/ = QByteArray(),
				const QByteArray& /*parentTenantId*/ = QByteArray()) override { return {}; }
	virtual QByteArray CreatePartnerTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/,
				const QByteArray& /*creatorTenantId*/,
				const QByteArrayList& /*permissions*/) override { return QByteArray(); }
	virtual bool RemoveTenant(const QByteArray& /*tenantId*/) override { return false; }
	virtual bool UpdateTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/ = QByteArray(),
				bool /*updateOwner*/ = false) override { return false; }
	virtual bool SetTenantActive(const QByteArray& /*tenantId*/, bool /*isActive*/) override { return false; }
	virtual bool SetTenantPermissions(const QByteArray& /*tenantId*/, const QByteArrayList& /*permissions*/) override { return false; }
	virtual QByteArray GetSystemTenantId() const override { return {}; }
	virtual bool EnsureSystemTenant() override { return false; }
};


class CTestTenantMembershipManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantMembershipManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestTenantMembershipManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantMembershipManager);
	I_END_COMPONENT;

	QByteArray m_userId;
	QByteArray m_tenantId;
	QByteArrayList m_permissions;
	bool m_hasMembership = false;
	bool m_isReadFailure = false;

	virtual MembershipIds GetMembershipsByTenant(const QByteArray& /*tenantId*/, bool* isReadPtr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}

		return {};
	}
	virtual MembershipIds GetMembershipsByUser(const QByteArray& userId, bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isReadFailure;
		}
		if (m_isReadFailure || !m_hasMembership || userId != m_userId){
			return {};
		}
		return {QByteArrayLiteral("membership")};
	}
	virtual imtauth::ITenantMembershipUniquePtr GetMembership(const QByteArray& membershipId) const override
	{
		if (membershipId != QByteArrayLiteral("membership")){
			return {};
		}
		return FindMembership(m_userId, m_tenantId);
	}
	virtual imtauth::ITenantMembershipUniquePtr FindMembership(
				const QByteArray& userId,
				const QByteArray& tenantId,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isReadFailure;
		}
		if (m_isReadFailure || !m_hasMembership || userId != m_userId || tenantId != m_tenantId){
			return {};
		}

		imtauth::ITenantMembershipUniquePtr membershipPtr(new imtauth::CIdentifiableTenantMembership);
		membershipPtr->SetUserId(m_userId);
		membershipPtr->SetTenantId(m_tenantId);
		membershipPtr->SetActive(true);
		membershipPtr->SetOrganizationPermissions(m_permissions);

		return membershipPtr;
	}
	virtual QByteArray AddMembership(const QByteArray& /*userId*/, const QByteArray& /*tenantId*/) override { return {}; }
	virtual bool RemoveMembership(const QByteArray& /*membershipId*/) override { return false; }
	virtual bool UpdateMembershipOrganizationPermissions(const QByteArray& /*membershipId*/, const QByteArrayList& /*permissions*/) override { return false; }
	bool FindMemberships(const QByteArrayList& userIds, const QByteArray& tenantId, std::vector<imtauth::ITenantMembershipUniquePtr>& memberships) const override
	{
		memberships.clear();
		for (const QByteArray& userId : userIds){
			imtauth::ITenantMembershipUniquePtr membershipPtr = FindMembership(userId, tenantId);
			if (membershipPtr.IsValid()){
				memberships.push_back(std::move(membershipPtr));
			}
		}

		return true;
	}
	virtual bool IsMember(const QByteArray& /*userId*/, const QByteArray& /*tenantId*/) const override { return m_hasMembership; }
};


class CTestBindingManagerComp:
			public icomp::CComponentBase,
			virtual public imtauth::ITenantEntityBindingManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestBindingManagerComp);
		I_REGISTER_INTERFACE(imtauth::ITenantEntityBindingManager);
	I_END_COMPONENT;

	bool m_isReadFailure = false;

	virtual bool AddBinding(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveBinding(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveAllBindingsForEntity(const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) override { return false; }
	virtual bool RemoveAllBindingsForTenant(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/) override { return false; }
	virtual bool HasBinding(
				const QByteArray& /*tenantId*/,
				const QByteArray& /*entityType*/,
				const QByteArray& /*entityId*/,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isReadFailure;
		}
		return false;
	}
	virtual bool FindBoundEntityIds(const QByteArray& tenantId, const QByteArray& entityType, const QByteArrayList& entityIds, QSet<QByteArray>& boundIds) const override
	{
		boundIds.clear();
		for (const QByteArray& entityId : entityIds){
			bool isRead = true;
			if (tenantId.isEmpty() ? HasOrganizationBinding(entityType, entityId, &isRead) : HasBinding(tenantId, entityType, entityId, &isRead)){
				boundIds.insert(entityId);
			}
			if (!isRead){
				return false;
			}
		}

		return true;
	}

	virtual QByteArrayList GetEntityIds(const QByteArray& /*tenantId*/, const QByteArray& /*entityType*/) const override { return {}; }
	virtual QByteArrayList GetTenantIds(const QByteArray& /*entityType*/, const QByteArray& /*entityId*/) const override { return {}; }
	virtual bool HasOrganizationBinding(
				const QByteArray& /*entityType*/,
				const QByteArray& /*entityId*/,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = !m_isReadFailure;
		}
		return false;
	}
};


class CTestDelegatedAccess:
			public icomp::CComponentBase,
			virtual public imtauth::IDelegatedAccess
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CTestDelegatedAccess);
		I_REGISTER_INTERFACE(imtauth::IDelegatedAccess);
	I_END_COMPONENT;

	QByteArrayList m_permissions;

	virtual QByteArrayList GetDelegatedPermissions(
				const QByteArray& /*userId*/,
				const QByteArray& /*targetTenantId*/,
				const QByteArray& /*productId*/,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return m_permissions;
	}
	virtual QByteArrayList GetDelegatingTenantIds(
				const QByteArray& /*userId*/,
				const QByteArray& /*productId*/,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return {};
	}
	virtual bool HasDelegatedAccess(
				const QByteArray& /*userId*/,
				const QByteArray& /*targetTenantId*/,
				const QByteArray& /*productId*/,
				bool* isReadPtr = nullptr) const override
	{
		if (isReadPtr != nullptr){
			*isReadPtr = true;
		}
		return !m_permissions.isEmpty();
	}
};


class CSpaceAccessFixture
{
public:
	CSpaceAccessFixture()
	{
		users->InitComponent();
		tenants->InitComponent();
		memberships->InitComponent();
		bindings->InitComponent();
		delegatedAccess->InitComponent();

		controller->SetRef("UserCollection", users);
		controller->SetRef("TenantManager", tenants);
		controller->SetRef("TenantMembershipManager", memberships);
		controller->SetRef("BindingManager", bindings);
		controller->SetRef("DelegatedAccess", delegatedAccess);
		controller->InitComponent();
	}

	void AddUser(const QByteArray& userId, const QByteArrayList& permissions = {}, const QByteArrayList& roles = {})
	{
		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid(userId);
		user.SetId(userId);
		user.SetLocalPermissions("Product", permissions);
		user.SetRoles("Product", roles);
		QVERIFY(users->InsertNewObject("User", QString(), QString(), &user, userId) == userId);
	}

	imtgql::CGqlRequest MakeRequest(const QByteArray& userId, const QByteArray& token = QByteArrayLiteral("session-token"))
	{
		imtgql::CGqlRequest request;
		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		contextPtr->SetUserId(userId);
		contextPtr->SetToken(token);
		contextPtr->SetProductId("Product");
		contextPtr->SetPrincipalKind(imtgql::IGqlContext::PK_USER);
		request.SetGqlContext(imtgql::IGqlContextSharedPtr::CreateFromUnique(std::move(contextPtr)));

		return request;
	}

	icomp::TSimSharedComponentPtr<CTestSpaceAccessUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestTenantManagerComp> tenants;
	icomp::TSimSharedComponentPtr<CTestTenantMembershipManagerComp> memberships;
	icomp::TSimSharedComponentPtr<CTestBindingManagerComp> bindings;
	icomp::TSimSharedComponentPtr<CTestDelegatedAccess> delegatedAccess;
	icomp::TSimSharedComponentPtr<CTestAuthorizationControllerComp> controller;
};


const QString s_notificationRefusal = QStringLiteral("Accept the system use notification to sign in");


class CFixture
{
public:
	/**
		\param isNotificationConfigured	false: the controller has no parameters of the notification
	*/
	explicit CFixture(bool isNotificationConfigured = true)
	{
		users->InitComponent();
		lockout->InitComponent();
		externalLogin->InitComponent();

		text->SetBoolAttr("IsReadOnly", false);
		text->InitComponent();
		acknowledgment->InitComponent();

		controller->SetRef("UserCollection", users);
		controller->SetRef("AccountLockoutController", lockout);
		controller->SetRef("ExternalLoginController", externalLogin);
		if (isNotificationConfigured){
			controller->SetRef("SystemUseNotificationTextParam", text);
			controller->SetRef("SystemUseNotificationAcknowledgmentParam", acknowledgment);
		}
		controller->InitComponent();
	}

	void SetNotification(const QString& notificationText, bool isAcknowledgmentRequired)
	{
		text->SetText(notificationText);
		acknowledgment->SetEnabled(isAcknowledgmentRequired);
	}

	sdl::V1_0::imtauth::CSystemUseNotification GetNotification()
	{
		imtgql::CGqlRequest request;
		request.SetCommandId(sdl::V1_0::imtauth::CGetSystemUseNotificationGqlRequest::GetCommandId());

		QString errorMessage;
		const sdl::V1_0::imtauth::CGetSystemUseNotificationGqlRequest notificationRequest(request, false);

		return controller->OnGetSystemUseNotification(notificationRequest, request, errorMessage);
	}

	/**
		Sign-in of an unknown user: passing the notification check it ends as a failed attempt.
		\param accepted	0: not sent, 1: true, -1: false
		\return the error message of the sign-in
	*/
	QString SignIn(const QByteArray& commandId, int accepted)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("login", QVariant(QStringLiteral("nobody")));
		input.InsertParam("password", QVariant(QStringLiteral("Some_Pass_1")));
		input.InsertParam("productId", QVariant(QStringLiteral("Puma")));
		if (accepted != 0){
			input.InsertParam("systemUseNotificationAccepted", QVariant(accepted > 0));
		}

		imtgql::CGqlRequest request;
		request.SetCommandId(commandId);
		request.AddParam("input", input);

		QString errorMessage;
		if (commandId == sdl::V1_0::imtauth::CUserTokenGqlRequest::GetCommandId()){
			const sdl::V1_0::imtauth::CUserTokenGqlRequest userTokenRequest(request, false);
			controller->OnUserToken(userTokenRequest, request, errorMessage);
		}
		else{
			const sdl::V1_0::imtauth::CAuthorizationGqlRequest authorizationRequest(request, false);
			controller->OnAuthorization(authorizationRequest, request, errorMessage);
		}

		return errorMessage;
	}

	/**
		\return the message of the answer, empty if the login was started
	*/
	QString BeginExternalLogin(bool isLink, bool isAccepted, const QByteArray& languageId = QByteArray())
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("providerId", QVariant(QStringLiteral("google")));
		input.InsertParam("productId", QVariant(QStringLiteral("Puma")));
		input.InsertParam("link", QVariant(isLink));
		input.InsertParam("systemUseNotificationAccepted", QVariant(isAccepted));

		imtgql::CGqlRequest request;
		request.SetCommandId(sdl::V1_0::imtauth::CBeginExternalLoginGqlRequest::GetCommandId());
		request.AddParam("input", input);

		imtgql::CGqlContext* gqlContextPtr = new imtgql::CGqlContext();
		gqlContextPtr->SetLanguageId(languageId);
		request.SetGqlContext(imtgql::IGqlContextSharedPtr(gqlContextPtr));

		QString errorMessage;
		const sdl::V1_0::imtauth::CBeginExternalLoginGqlRequest beginRequest(request, false);
		const sdl::V1_0::imtauth::CBeginExternalLoginPayload payload = controller->OnBeginExternalLogin(beginRequest, request, errorMessage);

		return payload.message.HasValue() ? *payload.message : QString();
	}

	int GetFailedAttemptCount()
	{
		return lockout->m_failedAttemptCount;
	}

	int GetBeginCount()
	{
		return externalLogin->m_beginCount;
	}

	icomp::TSimSharedComponentPtr<imtbase::CObjectCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestAccountLockoutControllerComp> lockout;
	icomp::TSimSharedComponentPtr<CTestExternalLoginControllerComp> externalLogin;
	icomp::TSimSharedComponentPtr<iprm::CTextParamComp> text;
	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> acknowledgment;
	icomp::TSimSharedComponentPtr<CTestAuthorizationControllerComp> controller;
};


/**
	Finishing of external sign-ins: the user "erin" was signed in by the provider.
*/
class CExternalSignInFixture
{
public:
	explicit CExternalSignInFixture(bool isProviderFactorTrusted = true)
	{
		users->InitComponent();
		lockout->InitComponent();
		externalLogin->InitComponent();
		mfa->InitComponent();
		credentials->InitComponent();

		controller->SetRef("UserCollection", users);
		controller->SetRef("AccountLockoutController", lockout);
		controller->SetRef("ExternalLoginController", externalLogin);
		controller->SetRef("MfaManager", mfa);
		controller->SetBoolAttr("TrustExternalMultiFactor", isProviderFactorTrusted);
		controller->InsertMultiRef("CredentialControllers", credentials);
		controller->InsertMultiAttr("SystemIds", QByteArray());
		controller->InitComponent();

		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid("erin");
		user.SetId("erin");
		user.SetMail(QStringLiteral("erin@corp.example"));
		user.SetEnabled(true);
		users->InsertNewObject("User", QString(), QString(), &user, "erin");

		externalLogin->m_result.status = imtauth::IExternalLoginController::LS_SIGNED_IN;
		externalLogin->m_result.userId = "erin";
		externalLogin->m_result.providerId = "corp";
		externalLogin->m_result.subject = QStringLiteral("erin-sub");
	}

	sdl::V1_0::imtauth::CExternalLoginPayload Complete(const QString& mfaCode = QString(), const QVariant& browserKey = QVariant(), bool isBrowserKeyRequired = false)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("loginId", QVariant(QStringLiteral("login-1")));
		if (!mfaCode.isEmpty()){
			input.InsertParam("mfaCode", QVariant(mfaCode));
		}

		if (browserKey.isValid()){
			input.InsertParam("browserKey", browserKey);
			input.InsertParam("browserKeyRequired", QVariant(isBrowserKeyRequired));
		}

		imtgql::CGqlRequest request;
		request.SetCommandId(sdl::V1_0::imtauth::CCompleteExternalLoginGqlRequest::GetCommandId());
		request.AddParam("input", input);

		QString errorMessage;
		const sdl::V1_0::imtauth::CCompleteExternalLoginGqlRequest completeRequest(request, false);

		return controller->OnCompleteExternalLogin(completeRequest, request, errorMessage);
	}

	/**
		Adds a user who signs in with a password of the internal system.
	*/
	void AddPasswordUser(const QByteArray& login, const QString& mail)
	{
		imtauth::CIdentifiableUserInfo user;
		user.SetObjectUuid(login);
		user.SetId(login);
		user.SetMail(mail);
		user.SetEnabled(true);

		imtauth::IUserInfo::SystemInfo systemInfo;
		user.AddToSystem(systemInfo);

		users->InsertNewObject("User", QString(), QString(), &user, login);
	}

	sdl::V1_0::imtauth::CAuthorizationPayload SignIn(const QString& login, const QString& password, QString& errorMessage)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("login", QVariant(login));
		input.InsertParam("password", QVariant(password));
		input.InsertParam("productId", QVariant(QStringLiteral("Puma")));

		imtgql::CGqlRequest request;
		request.SetCommandId(sdl::V1_0::imtauth::CAuthorizationGqlRequest::GetCommandId());
		request.AddParam("input", input);

		errorMessage.clear();
		const sdl::V1_0::imtauth::CAuthorizationGqlRequest authorizationRequest(request, false);

		return controller->OnAuthorization(authorizationRequest, request, errorMessage);
	}

	sdl::V1_0::imtauth::CFindExternalLoginProviderPayload FindProvider(const QString& email)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("email", QVariant(email));

		imtgql::CGqlRequest request;
		request.SetCommandId(sdl::V1_0::imtauth::CFindExternalLoginProviderGqlRequest::GetCommandId());
		request.AddParam("input", input);

		QString errorMessage;
		const sdl::V1_0::imtauth::CFindExternalLoginProviderGqlRequest findRequest(request, false);

		return controller->OnFindExternalLoginProvider(findRequest, request, errorMessage);
	}

	static QByteArray GetStatus(const sdl::V1_0::imtauth::CExternalLoginPayload& payload)
	{
		return payload.status.HasValue() ? *payload.status : QByteArray();
	}

	icomp::TSimSharedComponentPtr<CTestSpaceAccessUserCollectionComp> users;
	icomp::TSimSharedComponentPtr<CTestAccountLockoutControllerComp> lockout;
	icomp::TSimSharedComponentPtr<CTestExternalLoginControllerComp> externalLogin;
	icomp::TSimSharedComponentPtr<CTestMfaManagerComp> mfa;
	icomp::TSimSharedComponentPtr<CTestCredentialControllerComp> credentials;
	icomp::TSimSharedComponentPtr<CTestAuthorizationControllerComp> controller;
};


} // anonymous namespace


// GetSystemUseNotification

void CAuthorizationControllerTest::testGetSystemUseNotification_NotConfigured()
{
	CFixture fixture(false);

	const sdl::V1_0::imtauth::CSystemUseNotification notification = fixture.GetNotification();
	QVERIFY(notification.enabled.HasValue());
	QVERIFY(!*notification.enabled);
	QVERIFY(notification.acknowledgmentRequired.HasValue());
	QVERIFY(!*notification.acknowledgmentRequired);

	// Without the parameters nothing needs to be accepted
	QVERIFY(fixture.SignIn(sdl::V1_0::imtauth::CAuthorizationGqlRequest::GetCommandId(), 0) != s_notificationRefusal);
	QCOMPARE(fixture.GetFailedAttemptCount(), 1);
}


void CAuthorizationControllerTest::testGetSystemUseNotification_TextAndAcknowledgment()
{
	CFixture fixture;
	fixture.SetNotification(QStringLiteral("  Authorized use only.\nUse is monitored.  "), false);

	sdl::V1_0::imtauth::CSystemUseNotification notification = fixture.GetNotification();
	QVERIFY(notification.enabled.HasValue() && *notification.enabled);
	QVERIFY(notification.text.HasValue());
	QCOMPARE(*notification.text, QStringLiteral("Authorized use only.\nUse is monitored."));
	QVERIFY(notification.acknowledgmentRequired.HasValue());
	QVERIFY(!*notification.acknowledgmentRequired);

	fixture.SetNotification(QStringLiteral("Authorized use only."), true);

	notification = fixture.GetNotification();
	QVERIFY(notification.enabled.HasValue() && *notification.enabled);
	QVERIFY(notification.acknowledgmentRequired.HasValue() && *notification.acknowledgmentRequired);
}


void CAuthorizationControllerTest::testGetSystemUseNotification_EmptyTextNeedsNoAcknowledgment()
{
	CFixture fixture;
	fixture.SetNotification(QStringLiteral(" \n\t "), true);

	const sdl::V1_0::imtauth::CSystemUseNotification notification = fixture.GetNotification();
	QVERIFY(notification.enabled.HasValue());
	QVERIFY(!*notification.enabled);
	QVERIFY(notification.acknowledgmentRequired.HasValue());
	QVERIFY(!*notification.acknowledgmentRequired);

	// No text to read, nothing to accept
	QVERIFY(fixture.SignIn(sdl::V1_0::imtauth::CAuthorizationGqlRequest::GetCommandId(), 0) != s_notificationRefusal);
	QCOMPARE(fixture.GetFailedAttemptCount(), 1);
}


// Sign-in

void CAuthorizationControllerTest::testAuthorization_RefusedWithoutAcceptanceBeforeCredentials()
{
	CFixture fixture;
	fixture.SetNotification(QStringLiteral("Authorized use only."), true);

	QCOMPARE(fixture.SignIn(sdl::V1_0::imtauth::CAuthorizationGqlRequest::GetCommandId(), 0), s_notificationRefusal);
	QCOMPARE(fixture.SignIn(sdl::V1_0::imtauth::CAuthorizationGqlRequest::GetCommandId(), -1), s_notificationRefusal);

	// The refusal tells nothing about the account and is no failed attempt
	QCOMPARE(fixture.GetFailedAttemptCount(), 0);
}


void CAuthorizationControllerTest::testAuthorization_AcceptedGoesOnToCredentials()
{
	CFixture fixture;
	fixture.SetNotification(QStringLiteral("Authorized use only."), true);

	const QString errorMessage = fixture.SignIn(sdl::V1_0::imtauth::CAuthorizationGqlRequest::GetCommandId(), 1);
	QVERIFY2(errorMessage.startsWith(QStringLiteral("Invalid login or password")), qPrintable(errorMessage));
	QCOMPARE(fixture.GetFailedAttemptCount(), 1);
}


void CAuthorizationControllerTest::testAuthorization_NoAcceptanceNeededWithoutAcknowledgment()
{
	CFixture fixture;
	fixture.SetNotification(QStringLiteral("Authorized use only."), false);

	const QString errorMessage = fixture.SignIn(sdl::V1_0::imtauth::CAuthorizationGqlRequest::GetCommandId(), 0);
	QVERIFY2(errorMessage.startsWith(QStringLiteral("Invalid login or password")), qPrintable(errorMessage));
	QCOMPARE(fixture.GetFailedAttemptCount(), 1);
}


void CAuthorizationControllerTest::testUserToken_RefusedWithoutAcceptanceBeforeCredentials()
{
	CFixture fixture;
	fixture.SetNotification(QStringLiteral("Authorized use only."), true);

	QCOMPARE(fixture.SignIn(sdl::V1_0::imtauth::CUserTokenGqlRequest::GetCommandId(), 0), s_notificationRefusal);
	QCOMPARE(fixture.GetFailedAttemptCount(), 0);

	const QString errorMessage = fixture.SignIn(sdl::V1_0::imtauth::CUserTokenGqlRequest::GetCommandId(), 1);
	QVERIFY2(errorMessage.startsWith(QStringLiteral("Invalid login or password")), qPrintable(errorMessage));
	QCOMPARE(fixture.GetFailedAttemptCount(), 1);
}


// Sign-in with an external account

void CAuthorizationControllerTest::testBeginExternalLogin_RefusedWithoutAcceptance()
{
	CFixture fixture;
	fixture.SetNotification(QStringLiteral("Authorized use only."), true);

	QCOMPARE(fixture.BeginExternalLogin(false, false), s_notificationRefusal);
	QCOMPARE(fixture.GetBeginCount(), 0);

	QCOMPARE(fixture.BeginExternalLogin(false, true), QString());
	QCOMPARE(fixture.GetBeginCount(), 1);
}


void CAuthorizationControllerTest::testBeginExternalLogin_LanguageOfApplication()
{
	CFixture fixture;

	QCOMPARE(fixture.BeginExternalLogin(false, true, "de_DE"), QString());
	QCOMPARE(fixture.externalLogin->m_beginLanguageId, QByteArrayLiteral("de_DE"));
}


void CAuthorizationControllerTest::testBeginExternalLogin_LinkNeedsNoAcceptance()
{
	CFixture fixture;
	fixture.SetNotification(QStringLiteral("Authorized use only."), true);

	// Linking happens in a session: it is refused for the missing session, not for the notification
	const QString message = fixture.BeginExternalLogin(true, false);
	QVERIFY(!message.isEmpty());
	QVERIFY(message != s_notificationRefusal);
	QCOMPARE(fixture.GetBeginCount(), 0);
}


void CAuthorizationControllerTest::testFindExternalLoginProvider_ByDomain()
{
	CExternalSignInFixture fixture;

	sdl::V1_0::imtauth::CFindExternalLoginProviderPayload payload = fixture.FindProvider(QStringLiteral("Someone@Corp.Example"));
	QVERIFY(payload.provider.HasValue());
	QCOMPARE(*payload.provider->id, QByteArrayLiteral("corp"));
	QCOMPARE(*payload.provider->name, QStringLiteral("Corp SSO"));
	QVERIFY(payload.passwordSignInDisabled.HasValue() && *payload.passwordSignInDisabled);

	payload = fixture.FindProvider(QStringLiteral("someone@example.com"));
	QVERIFY(!payload.provider.HasValue());
	QVERIFY(payload.passwordSignInDisabled.HasValue() && !*payload.passwordSignInDisabled);
}


void CAuthorizationControllerTest::testAuthorization_PasswordRefusedWhereTheProviderIsRequired()
{
	CExternalSignInFixture fixture;
	fixture.AddPasswordUser("frank", QStringLiteral("frank@corp.example"));

	// A wrong password tells nothing about the organization
	QString errorMessage;
	sdl::V1_0::imtauth::CAuthorizationPayload payload = fixture.SignIn(QStringLiteral("frank"), QStringLiteral("Wrong_Pass_1"), errorMessage);
	QVERIFY2(errorMessage.startsWith(QStringLiteral("Invalid login or password")), qPrintable(errorMessage));
	QVERIFY(!payload.externalProviderRequired.HasValue());
	QCOMPARE(fixture.lockout->m_failedAttemptCount, 1);

	// The right password is refused, by the login and by the e-mail: the organization signs in with its provider
	for (const QString& name : {QStringLiteral("frank"), QStringLiteral("Frank@Corp.Example")}){
		payload = fixture.SignIn(name, QStringLiteral("Right_Pass_1"), errorMessage);
		QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
		QVERIFY(payload.externalProviderRequired.HasValue());
		QCOMPARE(*payload.externalProviderRequired->id, QByteArrayLiteral("corp"));
		QCOMPARE(*payload.externalProviderRequired->name, QStringLiteral("Corp SSO"));
		QVERIFY(!payload.token.HasValue() || payload.token->isEmpty());
		QVERIFY(!payload.refreshToken.HasValue() || payload.refreshToken->isEmpty());
	}

	// A login that looks like an e-mail of another domain does not hide the e-mail of the user
	fixture.AddPasswordUser("hank@personal.example", QStringLiteral("hank@corp.example"));
	payload = fixture.SignIn(QStringLiteral("hank@personal.example"), QStringLiteral("Right_Pass_1"), errorMessage);
	QVERIFY2(errorMessage.isEmpty(), qPrintable(errorMessage));
	QVERIFY(payload.externalProviderRequired.HasValue());
	QCOMPARE(*payload.externalProviderRequired->id, QByteArrayLiteral("corp"));
	QVERIFY(!payload.token.HasValue() || payload.token->isEmpty());

	// Another domain keeps the password
	fixture.AddPasswordUser("grace", QStringLiteral("grace@example.com"));
	payload = fixture.SignIn(QStringLiteral("grace"), QStringLiteral("Right_Pass_1"), errorMessage);
	QVERIFY(!payload.externalProviderRequired.HasValue());
}


void CAuthorizationControllerTest::testCompleteExternalLogin_BrowserKeyIsChecked()
{
	CExternalSignInFixture fixture;
	fixture.externalLogin->m_result.browserKeyHash = imtauth::ExternalHttp::HashBrowserKey("browser-key-1");

	// The OAuth page sends the cookie of its browser: another browser does not finish the sign-in
	sdl::V1_0::imtauth::CExternalLoginPayload payload = fixture.Complete(QString(), QVariant(QStringLiteral("browser-key-2")), true);
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("Failed"));
	QVERIFY(!payload.authorization.HasValue());

	// Neither does a browser without the cookie
	payload = fixture.Complete(QString(), QVariant(QStringLiteral("")), true);
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("Failed"));
	QVERIFY(fixture.externalLogin->m_registeredSessionIds.isEmpty());

	payload = fixture.Complete(QString(), QVariant(QStringLiteral("browser-key-1")), true);
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("SignedIn"));
	QVERIFY(payload.authorization.HasValue());

	// A wrong key is refused also when the caller does not require it
	payload = fixture.Complete(QString(), QVariant(QStringLiteral("browser-key-2")));
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("Failed"));

	// The application polls without a browser key: its login ID is the secret
	payload = fixture.Complete();
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("SignedIn"));

	// The QML model of an application sends the key it does not know as an empty text
	payload = fixture.Complete(QString(), QVariant(QStringLiteral("")));
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("SignedIn"));
	QVERIFY(payload.authorization.HasValue());
}


void CAuthorizationControllerTest::testCompleteExternalLogin_AsksForSecondFactor()
{
	CExternalSignInFixture fixture;
	fixture.mfa->m_enrolledUserIds << "erin";

	// The provider signed in with one factor: the local one is still needed
	sdl::V1_0::imtauth::CExternalLoginPayload payload = fixture.Complete();
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("MfaRequired"));
	QVERIFY(!payload.authorization.HasValue());
	QCOMPARE(fixture.externalLogin->m_returnedResults.value("login-1").secondFactorAttempts, 1);

	// A wrong code is a failed attempt; the login waits for the next code
	payload = fixture.Complete(QStringLiteral("000000"));
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("MfaRequired"));
	QVERIFY(payload.message.HasValue() && !payload.message->isEmpty());
	QCOMPARE(fixture.lockout->m_failedAttemptCount, 1);
	QCOMPARE(fixture.externalLogin->m_returnedResults.value("login-1").secondFactorAttempts, 2);

	payload = fixture.Complete(QStringLiteral("123456"));
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("SignedIn"));
	QVERIFY(payload.authorization.HasValue());
	QVERIFY(fixture.externalLogin->m_returnedResults.isEmpty());
}


void CAuthorizationControllerTest::testCompleteExternalLogin_SecondFactorTriesAreLimited()
{
	CExternalSignInFixture fixture;
	fixture.mfa->m_enrolledUserIds << "erin";

	QCOMPARE(CExternalSignInFixture::GetStatus(fixture.Complete()), QByteArrayLiteral("MfaRequired"));
	for (int i = 0; i < 3; ++i){
		QCOMPARE(CExternalSignInFixture::GetStatus(fixture.Complete(QStringLiteral("000000"))), QByteArrayLiteral("MfaRequired"));
	}

	// The fifth return is refused: the client has to start a new sign-in
	const sdl::V1_0::imtauth::CExternalLoginPayload payload = fixture.Complete(QStringLiteral("000000"));
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("Failed"));
	QVERIFY(fixture.externalLogin->m_returnedResults.isEmpty());
}


void CAuthorizationControllerTest::testCompleteExternalLogin_TrustsSecondFactorOfProvider()
{
	CExternalSignInFixture fixture;
	fixture.mfa->m_enrolledUserIds << "erin";
	fixture.externalLogin->m_result.isMultiFactorAuthenticated = true;

	const sdl::V1_0::imtauth::CExternalLoginPayload payload = fixture.Complete();
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("SignedIn"));
	QCOMPARE(fixture.mfa->m_verifyCount, 0);
}


void CAuthorizationControllerTest::testCompleteExternalLogin_SecondFactorOfOwnPageIsNotAskedAgain()
{
	// The factors of a provider are not trusted here ...
	CExternalSignInFixture providerFixture(false);
	providerFixture.mfa->m_enrolledUserIds << "erin";
	providerFixture.externalLogin->m_result.isMultiFactorAuthenticated = true;
	QCOMPARE(CExternalSignInFixture::GetStatus(providerFixture.Complete()), QByteArrayLiteral("MfaRequired"));

	// ... but the code was checked by the sign-in page of this server
	CExternalSignInFixture fixture(false);
	fixture.mfa->m_enrolledUserIds << "erin";
	fixture.externalLogin->m_result.isSecondFactorChecked = true;
	QCOMPARE(CExternalSignInFixture::GetStatus(fixture.Complete()), QByteArrayLiteral("SignedIn"));
	QCOMPARE(fixture.mfa->m_verifyCount, 0);
}


void CAuthorizationControllerTest::testCompleteExternalLogin_RequiredSecondFactorWithoutPassword()
{
	CExternalSignInFixture fixture;
	fixture.mfa->m_isRequired = true;

	// Erin has no password to set up a second factor with: the provider has to check one
	const sdl::V1_0::imtauth::CExternalLoginPayload payload = fixture.Complete();
	QCOMPARE(CExternalSignInFixture::GetStatus(payload), QByteArrayLiteral("Failed"));
	QVERIFY(!payload.authorization.HasValue());
	QVERIFY(fixture.externalLogin->m_returnedResults.isEmpty());
}


// GetSpaceAccess

void CAuthorizationControllerTest::testGetSpaceAccess_OwnerCreatorAndMember()
{
	const QByteArray ownerId = QByteArrayLiteral("owner");
	const QByteArray creatorId = QByteArrayLiteral("creator");
	const QByteArray memberId = QByteArrayLiteral("member");
	const QByteArray tenantId = QByteArrayLiteral("organization");
	const QByteArray viewPermission = QByteArrayLiteral("/Product/View");
	const QByteArray editPermission = QByteArrayLiteral("/Product/Edit");
	const QByteArrayList tenantPermissions{viewPermission, editPermission};
	const QByteArrayList memberPermissions{QByteArrayLiteral("/OrganizationManagement/Members/View")};

	CSpaceAccessFixture fixture;
	fixture.AddUser(ownerId, {viewPermission});
	fixture.AddUser(creatorId, {viewPermission});
	fixture.AddUser(memberId, {viewPermission});
	fixture.tenants->m_ownerId = ownerId;
	fixture.tenants->m_creatorId = creatorId;
	fixture.tenants->m_tenantPermissions = tenantPermissions;
	fixture.memberships->m_userId = memberId;
	fixture.memberships->m_tenantId = tenantId;
	fixture.memberships->m_permissions = memberPermissions;
	fixture.memberships->m_hasMembership = true;

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(ownerId), tenantId, imtbase::TT_ORGANIZATION, access));
	QVERIFY(access.hasAccess);
	QCOMPARE(access.permissions, tenantPermissions);
	QCOMPARE(access.organizationPermissions, QByteArrayList{imtauth::s_organizationManagementPermission});

	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(creatorId), tenantId, imtbase::TT_ORGANIZATION, access));
	QVERIFY(access.hasAccess);
	QVERIFY(access.permissions.isEmpty());
	QCOMPARE(access.organizationPermissions, QByteArrayList{imtauth::s_organizationManagementPermission});

	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(memberId), tenantId, imtbase::TT_ORGANIZATION, access));
	QVERIFY(access.hasAccess);
	QVERIFY(access.permissions.isEmpty());
	QCOMPARE(access.organizationPermissions, memberPermissions);

	// An omitted product must not combine personal grants across products.
	imtauth::CIdentifiableUserInfo personalUser;
	personalUser.SetLocalPermissions("Product", {viewPermission});
	personalUser.SetLocalPermissions("Other", {editPermission});
	QVERIFY(imtauthgql::GetEffectiveUserPermissions(memberId, personalUser, tenantId, {}, nullptr, nullptr, nullptr).isEmpty());
	QCOMPARE(personalUser.GetLocalPermissions("Product"), QByteArrayList{viewPermission});

	// Ownership follows the organization, while direct assignments stay in the personal space.
	fixture.tenants->m_ownerId = memberId;
	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(memberId), tenantId, imtbase::TT_ORGANIZATION, access));
	QCOMPARE(access.permissions, tenantPermissions);
	fixture.tenants->m_tenantPermissions.clear();
	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(memberId), tenantId, imtbase::TT_ORGANIZATION, access));
	QVERIFY(access.permissions.isEmpty());
	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(memberId), memberId, imtbase::TT_USER, access));
	QCOMPARE(access.permissions, QByteArrayList{viewPermission});
}


void CAuthorizationControllerTest::testGetSpaceAccess_NonmemberWithDelegatedAccess()
{
	const QByteArray userId = QByteArrayLiteral("nonmember");
	const QByteArray tenantId = QByteArrayLiteral("organization");
	CSpaceAccessFixture fixture;
	fixture.AddUser(userId);
	fixture.tenants->m_ownerId = QByteArrayLiteral("owner");
	fixture.tenants->m_creatorId = QByteArrayLiteral("creator");
	fixture.tenants->m_tenantPermissions = {QByteArrayLiteral("/Product/View")};
	fixture.delegatedAccess->m_permissions = {QByteArrayLiteral("/Product/View")};

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(userId), tenantId, imtbase::TT_ORGANIZATION, access));
	QVERIFY(!access.hasAccess);
	QVERIFY(!access.errorMessage.isEmpty());
}


void CAuthorizationControllerTest::testGetSpaceAccess_PersonalSpaceOwnership()
{
	const QByteArray userId = QByteArrayLiteral("user");
	const QByteArray otherUserId = QByteArrayLiteral("other-user");
	const QByteArray permission = QByteArrayLiteral("/Product/View");
	CSpaceAccessFixture fixture;
	fixture.AddUser(userId, {permission});

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(userId), userId, imtbase::TT_USER, access));
	QVERIFY(access.hasAccess);
	QCOMPARE(access.permissions, QByteArrayList{permission});

	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(userId), otherUserId, imtbase::TT_USER, access));
	QVERIFY(!access.hasAccess);
	QVERIFY(!access.errorMessage.isEmpty());
}


void CAuthorizationControllerTest::testGetSpaceAccess_PersonalAccessToken()
{
	const QByteArray userId = QByteArrayLiteral("user");
	CSpaceAccessFixture fixture;
	fixture.AddUser(userId);

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	QVERIFY(fixture.controller->GetSpaceAccess(
				fixture.MakeRequest(userId, QByteArrayLiteral("imt_pat_test-token")),
				userId,
				imtbase::TT_USER,
				access));
	QVERIFY(!access.hasAccess);
	QVERIFY(!access.errorMessage.isEmpty());
}


void CAuthorizationControllerTest::testGetSpaceAccess_FailedBindingRead()
{
	const QByteArray userId = QByteArrayLiteral("user");
	CSpaceAccessFixture fixture;
	fixture.AddUser(userId, {}, {QByteArrayLiteral("organization-role")});
	fixture.bindings->m_isReadFailure = true;

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	QVERIFY(!fixture.controller->GetSpaceAccess(fixture.MakeRequest(userId), userId, imtbase::TT_USER, access));
	QVERIFY(!access.hasAccess);
}


void CAuthorizationControllerTest::testGetSpaceAccess_FailedMembershipRead()
{
	const QByteArray userId = QByteArrayLiteral("nonmember");
	const QByteArray tenantId = QByteArrayLiteral("organization");
	CSpaceAccessFixture fixture;
	fixture.AddUser(userId);
	fixture.tenants->m_ownerId = QByteArrayLiteral("owner");
	fixture.tenants->m_creatorId = QByteArrayLiteral("creator");
	fixture.memberships->m_isReadFailure = true;

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	QVERIFY(!fixture.controller->GetSpaceAccess(fixture.MakeRequest(userId), tenantId, imtbase::TT_ORGANIZATION, access));
	QVERIFY(!access.hasAccess);
}


// GetPermissions and Authorization in the personal space

/**
	A member of an organization whose scope is the whole product keeps the permissions of the personal space there:
	GetPermissions and Authorization tell what the server allows in it.
*/
void CAuthorizationControllerTest::testGlobalPermissions_MemberOfAnOrganizationWithTheWholeScope()
{
	const QByteArray userId = QByteArrayLiteral("member");
	const QByteArray tenantId = QByteArrayLiteral("organization");
	const QByteArray viewPermission = QByteArrayLiteral("/Product/View");
	const QByteArray editPermission = QByteArrayLiteral("/Product/Edit");

	CSpaceAccessFixture fixture;
	fixture.AddUser(userId, {viewPermission, editPermission});
	fixture.tenants->m_ownerId = QByteArrayLiteral("owner");
	fixture.tenants->m_tenantPermissions = {viewPermission, editPermission};
	fixture.memberships->m_userId = userId;
	fixture.memberships->m_tenantId = tenantId;
	fixture.memberships->m_hasMembership = true;

	imtbase::IObjectCollection::DataPtr userDataPtr;
	QVERIFY(fixture.users->GetObjectData(userId, userDataPtr));
	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(userDataPtr.GetPtr());
	QVERIFY(userInfoPtr != nullptr);

	const QByteArrayList globalPermissions = fixture.controller->CalculateGlobalPermissions(*userInfoPtr, userId, "Product");
	QCOMPARE(globalPermissions, QByteArrayList({editPermission, viewPermission}));

	imtauthgql::ISpaceAccessProvider::SpaceAccess access;
	QVERIFY(fixture.controller->GetSpaceAccess(fixture.MakeRequest(userId), userId, imtbase::TT_USER, access));
	QVERIFY(access.hasAccess);

	QByteArrayList checkedPermissions = access.permissions;
	std::sort(checkedPermissions.begin(), checkedPermissions.end());
	QCOMPARE(globalPermissions, checkedPermissions);
}


void CAuthorizationControllerTest::testGlobalPermissions_UserWithoutOrganizations()
{
	const QByteArray userId = QByteArrayLiteral("user");
	const QByteArray viewPermission = QByteArrayLiteral("/Product/View");

	CSpaceAccessFixture fixture;
	fixture.AddUser(userId, {viewPermission});

	imtbase::IObjectCollection::DataPtr userDataPtr;
	QVERIFY(fixture.users->GetObjectData(userId, userDataPtr));
	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(userDataPtr.GetPtr());
	QVERIFY(userInfoPtr != nullptr);

	QCOMPARE(fixture.controller->CalculateGlobalPermissions(*userInfoPtr, userId, "Product"), QByteArrayList{viewPermission});
}


I_ADD_TEST(CAuthorizationControllerTest);


