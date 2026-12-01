// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CRateLimitTest.h"


// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <iprm/CEnableableParamComp.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtrest/CRateLimitedServletComp.h>
#include <imtrest/CRequestRateLimiterComp.h>


namespace
{


typedef imtrest::IRequestRateLimiter Limiter;


class CTestLimiterComp: public imtrest::CRequestRateLimiterComp
{
public:
	typedef imtrest::CRequestRateLimiterComp BaseClass;

	I_BEGIN_COMPONENT(CTestLimiterComp);
	I_END_COMPONENT;

	virtual qint64 GetCurrentTime() const override
	{
		return m_now;
	}

	qint64 m_now = 1000;
};


void Configure(icomp::TSimSharedComponentPtr<CTestLimiterComp>& limiter, int generalLimit, int sensitiveLimit, int maxClients)
{
	limiter->SetIntAttr("GeneralLimit", generalLimit);
	limiter->SetIntAttr("SensitiveLimit", sensitiveLimit);
	limiter->SetIntAttr("WindowSecs", 60);
	limiter->SetIntAttr("MaxClients", maxClients);
	limiter->InitComponent();
}


} // anonymous namespace


void CRateLimitTest::testLimiter_WindowAndBuckets()
{
	icomp::TSimSharedComponentPtr<CTestLimiterComp> limiterPtr;
	Configure(limiterPtr, 5, 2, 100);
	CTestLimiterComp& limiter = limiterPtr.GetImpl();

	qint64 retryAfterSecs = 0;
	QVERIFY(limiter.AcceptRequest("10.0.0.1", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("10.0.0.1", Limiter::B_SENSITIVE, retryAfterSecs));
	limiter.m_now += 10;
	QVERIFY(!limiter.AcceptRequest("10.0.0.1", Limiter::B_SENSITIVE, retryAfterSecs));
	QCOMPARE(retryAfterSecs, qint64(50));

	// The general bucket counts separately
	for (int index = 0; index < 5; ++index){
		QVERIFY(limiter.AcceptRequest("10.0.0.1", Limiter::B_GENERAL, retryAfterSecs));
	}
	QVERIFY(!limiter.AcceptRequest("10.0.0.1", Limiter::B_GENERAL, retryAfterSecs));

	// New windows (the general one started 10 s later)
	limiter.m_now += 60;
	QVERIFY(limiter.AcceptRequest("10.0.0.1", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("10.0.0.1", Limiter::B_GENERAL, retryAfterSecs));
	QCOMPARE(retryAfterSecs, qint64(0));
}


void CRateLimitTest::testLimiter_ClientsAreSeparate()
{
	icomp::TSimSharedComponentPtr<CTestLimiterComp> limiterPtr;
	Configure(limiterPtr, 0, 1, 100);
	CTestLimiterComp& limiter = limiterPtr.GetImpl();

	qint64 retryAfterSecs = 0;
	QVERIFY(limiter.AcceptRequest("10.0.0.1", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(!limiter.AcceptRequest("10.0.0.1", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("10.0.0.2", Limiter::B_SENSITIVE, retryAfterSecs));

	// 0 means no limit
	for (int index = 0; index < 1000; ++index){
		QVERIFY(limiter.AcceptRequest("10.0.0.1", Limiter::B_GENERAL, retryAfterSecs));
	}
}


void CRateLimitTest::testLimiter_BoundedClientTable()
{
	icomp::TSimSharedComponentPtr<CTestLimiterComp> limiterPtr;
	Configure(limiterPtr, 100, 100, 3);
	CTestLimiterComp& limiter = limiterPtr.GetImpl();

	qint64 retryAfterSecs = 0;
	QVERIFY(limiter.AcceptRequest("a", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("b", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("c", Limiter::B_SENSITIVE, retryAfterSecs));

	// Full: a new client is refused for sign-ins, but may use the rest of the server
	QVERIFY(!limiter.AcceptRequest("d", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("d", Limiter::B_GENERAL, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("a", Limiter::B_SENSITIVE, retryAfterSecs));

	// Ended windows make room
	limiter.m_now += 61;
	QVERIFY(limiter.AcceptRequest("d", Limiter::B_SENSITIVE, retryAfterSecs));
}


void CRateLimitTest::testLimiter_Disabled()
{
	icomp::TSimSharedComponentPtr<iprm::CEnableableParamComp> enabled;
	enabled->InitComponent();
	static_cast<iprm::IEnableableParam&>(enabled.GetImpl()).SetEnabled(false);

	icomp::TSimSharedComponentPtr<CTestLimiterComp> limiterPtr;
	limiterPtr->SetRef("EnabledParam", enabled);
	Configure(limiterPtr, 1, 1, 100);
	CTestLimiterComp& limiter = limiterPtr.GetImpl();

	qint64 retryAfterSecs = 0;
	QVERIFY(limiter.AcceptRequest("a", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("a", Limiter::B_SENSITIVE, retryAfterSecs));

	static_cast<iprm::IEnableableParam&>(enabled.GetImpl()).SetEnabled(true);
	QVERIFY(limiter.AcceptRequest("a", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(!limiter.AcceptRequest("a", Limiter::B_SENSITIVE, retryAfterSecs));
}


void CRateLimitTest::testClientKey_ProxiesAndIpv4Mapping()
{
	typedef imtrest::CRateLimitedServletComp Servlet;
	const QList<QHostAddress> proxies = {QHostAddress("10.0.0.5")};

	QCOMPARE(Servlet::GetClientKey(QHostAddress("192.168.1.7"), QByteArray(), proxies), QByteArray("192.168.1.7"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("::ffff:192.168.1.7"), QByteArray(), proxies), QByteArray("192.168.1.7"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("2001:db8::1"), QByteArray(), proxies), QByteArray("2001:db8::1"));

	// A client that is no trusted proxy cannot choose its key with the header
	QCOMPARE(Servlet::GetClientKey(QHostAddress("192.168.1.7"), "1.2.3.4", proxies), QByteArray("192.168.1.7"));

	// Behind the proxy: the address the proxy appended, not the ones the client sent
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.5"), "1.2.3.4, 203.0.113.9", proxies), QByteArray("203.0.113.9"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("::ffff:10.0.0.5"), "203.0.113.9", proxies), QByteArray("203.0.113.9"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.5"), "garbage", proxies), QByteArray("10.0.0.5"));
}


void CRateLimitTest::testSensitive_WholeWordsOnly()
{
	typedef imtrest::CRateLimitedServletComp Servlet;
	const QByteArrayList operations = {"Authorization", "UserToken", "CompleteMfaEnrollment"};

	QVERIFY(Servlet::IsSensitive("{\"query\":\"query Authorization($input: AuthorizationInput) {Authorization(input: $input){token}}\"}", operations));
	QVERIFY(Servlet::IsSensitive("mutation { CompleteMfaEnrollment(input: {}) { ok } }", operations));
	QVERIFY(Servlet::IsSensitive("UserToken", operations));

	// Parts of other names do not count
	QVERIFY(!Servlet::IsSensitive("{ GetAuthorizationRules { id } }", operations));
	QVERIFY(!Servlet::IsSensitive("{ UserTokens { id } }", operations));
	QVERIFY(!Servlet::IsSensitive(QByteArray(), operations));
	QVERIFY(!Servlet::IsSensitive("Authorization", QByteArrayList() << QByteArray()));
}


I_ADD_TEST(CRateLimitTest);


