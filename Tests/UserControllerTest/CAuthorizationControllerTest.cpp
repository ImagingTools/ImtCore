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
#include <imtauth/IAccountLockoutController.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/IExternalLoginController.h>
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
	Starts every login and counts the started ones.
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
	virtual bool HandleCallback(const QByteArray& /*state*/, const QByteArray& /*code*/, const QString& /*providerError*/, QString& /*message*/) const override
	{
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
				QByteArray& loginId,
				QString& authorizationUrl,
				QString& /*errorMessage*/) const override
	{
		++m_beginCount;

		loginId = QByteArrayLiteral("login-1");
		authorizationUrl = QStringLiteral("https://provider.example.com/authorize");

		return true;
	}

	virtual LoginResult TakeLoginResult(const QByteArray& /*loginId*/) const override
	{
		return LoginResult();
	}

	virtual LinkedAccounts GetLinkedAccounts(const QByteArray& /*userId*/) const override
	{
		return LinkedAccounts();
	}

	virtual bool UnlinkAccount(const QByteArray& /*userId*/, const QByteArray& /*providerId*/, QString& /*errorMessage*/) const override
	{
		return false;
	}

	mutable int m_beginCount = 0;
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
	virtual bool RemoveTenant(const QByteArray& /*tenantId*/) override { return false; }
	virtual bool UpdateTenant(
				const QByteArray& /*tenantId*/,
				const QString& /*tenantName*/,
				const QString& /*description*/,
				const QByteArray& /*ownerId*/ = QByteArray(),
				bool /*updateOwner*/ = false) override { return false; }
	virtual bool SetTenantActive(const QByteArray& /*tenantId*/, bool /*isActive*/) override { return false; }
	virtual bool SetTenantPermissions(const QByteArray& /*tenantId*/, const QByteArrayList& /*permissions*/) override { return false; }
	virtual bool SetTenantHierarchy(const QByteArray& /*tenantId*/, const QByteArray& /*parentTenantId*/) override { return false; }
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
	QString BeginExternalLogin(bool isLink, bool isAccepted)
	{
		imtgql::CGqlParamObject input;
		input.InsertParam("providerId", QVariant(QStringLiteral("google")));
		input.InsertParam("productId", QVariant(QStringLiteral("Puma")));
		input.InsertParam("link", QVariant(isLink));
		input.InsertParam("systemUseNotificationAccepted", QVariant(isAccepted));

		imtgql::CGqlRequest request;
		request.SetCommandId(sdl::V1_0::imtauth::CBeginExternalLoginGqlRequest::GetCommandId());
		request.AddParam("input", input);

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


