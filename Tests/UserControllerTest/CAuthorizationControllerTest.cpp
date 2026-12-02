// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CAuthorizationControllerTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <iprm/CEnableableParamComp.h>
#include <iprm/CTextParamComp.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtbase/CObjectCollectionComp.h>
#include <imtauth/IAccountLockoutController.h>
#include <imtauth/IExternalLoginController.h>
#include <imtauthgql/CAuthorizationControllerComp.h>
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


I_ADD_TEST(CAuthorizationControllerTest);


