// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CRateLimitTest.h"


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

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

	virtual qint64 GetCurrentSecsSinceEpoch() const override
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
	limiter->SetBoolAttr("Enabled", true);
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


void CRateLimitTest::testLimiter_FullTableDropsWhenWindowsEnd()
{
	icomp::TSimSharedComponentPtr<CTestLimiterComp> limiterPtr;
	Configure(limiterPtr, 100, 100, 3);
	CTestLimiterComp& limiter = limiterPtr.GetImpl();

	qint64 retryAfterSecs = 0;
	QVERIFY(limiter.AcceptRequest("a", Limiter::B_SENSITIVE, retryAfterSecs));
	limiter.m_now += 30;
	QVERIFY(limiter.AcceptRequest("b", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(limiter.AcceptRequest("c", Limiter::B_SENSITIVE, retryAfterSecs));

	// Full until the window of a ends
	limiter.m_now += 1;
	QVERIFY(!limiter.AcceptRequest("d", Limiter::B_SENSITIVE, retryAfterSecs));
	limiter.m_now += 28;
	QVERIFY(!limiter.AcceptRequest("d", Limiter::B_SENSITIVE, retryAfterSecs));

	// The window of a ended, the ones of b and c not
	limiter.m_now += 1;
	QVERIFY(limiter.AcceptRequest("d", Limiter::B_SENSITIVE, retryAfterSecs));
	QVERIFY(!limiter.AcceptRequest("e", Limiter::B_SENSITIVE, retryAfterSecs));

	limiter.m_now += 30;
	QVERIFY(limiter.AcceptRequest("e", Limiter::B_SENSITIVE, retryAfterSecs));

	// A clock set back does not keep the table full
	limiter.m_now -= 1000;
	QVERIFY(limiter.AcceptRequest("f", Limiter::B_SENSITIVE, retryAfterSecs));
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

	// Off unless switched on: a product that does not configure the limit is not limited
	icomp::TSimSharedComponentPtr<CTestLimiterComp> defaultLimiterPtr;
	defaultLimiterPtr->SetIntAttr("GeneralLimit", 1);
	defaultLimiterPtr->SetIntAttr("SensitiveLimit", 1);
	defaultLimiterPtr->InitComponent();
	for (int index = 0; index < 10; ++index){
		QVERIFY(defaultLimiterPtr.GetImpl().AcceptRequest("a", Limiter::B_SENSITIVE, retryAfterSecs));
	}
}


void CRateLimitTest::testClientKey_ProxiesAndIpv4Mapping()
{
	typedef imtrest::CRateLimitedServletComp Servlet;
	const QList<QHostAddress> proxies = {QHostAddress("10.0.0.5")};

	QCOMPARE(Servlet::GetClientKey(QHostAddress("192.168.1.7"), QByteArray(), proxies), QByteArray("192.168.1.7"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("::ffff:192.168.1.7"), QByteArray(), proxies), QByteArray("192.168.1.7"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("2001:db8::1"), QByteArray(), proxies), QByteArray("2001:db8::/64"));

	// A client that is no trusted proxy cannot choose its key with the header
	QCOMPARE(Servlet::GetClientKey(QHostAddress("192.168.1.7"), "1.2.3.4", proxies), QByteArray("192.168.1.7"));

	// Behind the proxy: the address the proxy appended, not the ones the client sent
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.5"), "1.2.3.4, 203.0.113.9", proxies), QByteArray("203.0.113.9"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("::ffff:10.0.0.5"), "203.0.113.9", proxies), QByteArray("203.0.113.9"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.5"), "garbage", proxies), QByteArray("10.0.0.5"));
}


void CRateLimitTest::testClientKey_ProxyChainAndIpv6Networks()
{
	typedef imtrest::CRateLimitedServletComp Servlet;
	const QList<QHostAddress> proxies = {QHostAddress("10.0.0.5"), QHostAddress("10.0.0.6")};

	// Read from the right over the trusted proxies: the client claims what it likes on the left
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.5"), "1.2.3.4, 203.0.113.9, 10.0.0.6", proxies), QByteArray("203.0.113.9"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.5"), "10.0.0.6", proxies), QByteArray("10.0.0.6"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.5"), "203.0.113.9, garbage", proxies), QByteArray("10.0.0.5"));
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.5"), "198.51.100.1, 2001:db8:1:2::7", proxies), QByteArray("2001:db8:1:2::/64"));

	// A whole IPv6 network is one client, another network is another one
	const QByteArray key = Servlet::GetClientKey(QHostAddress("2001:db8:0:5::1"), QByteArray(), proxies);
	QCOMPARE(Servlet::GetClientKey(QHostAddress("2001:db8:0:5:ffff:ffff:ffff:ffff"), QByteArray(), proxies), key);
	QVERIFY(Servlet::GetClientKey(QHostAddress("2001:db8:0:6::1"), QByteArray(), proxies) != key);
}


void CRateLimitTest::testParseAddresses_SeparatorsAndInvalidEntries()
{
	typedef imtrest::CRateLimitedServletComp Servlet;

	// One entry per line as the multi-line editor writes it, commas and semicolons as typed by hand
	QStringList invalidEntries;
	const QList<QHostAddress> addresses = Servlet::ParseAddresses("10.0.0.5\n 2001:db8::1 ,10.0.0.6;\r\nproxy.local\t\t::ffff:10.0.0.7\n\n", &invalidEntries);
	const QList<QHostAddress> expected = {QHostAddress("10.0.0.5"), QHostAddress("2001:db8::1"), QHostAddress("10.0.0.6"), QHostAddress("::ffff:10.0.0.7")};
	QCOMPARE(addresses, expected);
	QCOMPARE(invalidEntries, QStringList({"proxy.local"}));

	QVERIFY(Servlet::ParseAddresses(QString()).isEmpty());
	QVERIFY(Servlet::ParseAddresses(" \n,; ").isEmpty());

	// A mistyped address is reported, not taken as another one
	invalidEntries.clear();
	QVERIFY(Servlet::ParseAddresses("10.0.0.256 2001:db8::g", &invalidEntries).isEmpty());
	QCOMPARE(invalidEntries, QStringList({"10.0.0.256", "2001:db8::g"}));

	// The key behind a proxy taken from the parsed text
	QCOMPARE(Servlet::GetClientKey(QHostAddress("10.0.0.6"), "203.0.113.9", Servlet::ParseAddresses("10.0.0.5\n10.0.0.6")), QByteArray("203.0.113.9"));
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


void CRateLimitTest::testSensitive_EscapedJson()
{
	typedef imtrest::CRateLimitedServletComp Servlet;
	const QByteArrayList operations = {"Authorization", "UserToken"};

	// HTTP: the GraphQL request with an escaped name
	QVERIFY(Servlet::IsSensitive("{\"query\":\"mutation { \\u0041uthorization(input: {}) { token } }\"}", operations));
	QVERIFY(Servlet::IsSensitive("{\"query\":\"{ User\\u0054oken { token } }\"}", operations));

	// WebSocket: the GraphQL request is JSON in a string
	const QByteArray requestJson = "{\"query\":\"{ \\u0041uthorization(input: {}) { token } }\"}";
	QJsonObject payload;
	payload.insert(QStringLiteral("data"), QString::fromUtf8(requestJson));
	QJsonObject message;
	message.insert(QStringLiteral("type"), QStringLiteral("query"));
	message.insert(QStringLiteral("payload"), payload);
	const QByteArray messageJson = QJsonDocument(message).toJson(QJsonDocument::Compact);
	QVERIFY(!messageJson.contains("Authorization"));
	QVERIFY(Servlet::IsSensitive(messageJson, operations));
	QVERIFY(Servlet::IsSensitive(requestJson, operations));

	// Decoding does not make parts of other names count
	QVERIFY(!Servlet::IsSensitive("{\"query\":\"{ Get\\u0041uthorizationRules { id } }\"}", operations));
	QVERIFY(!Servlet::IsSensitive("{\"query\":", operations));
}


void CRateLimitTest::testSensitive_HeadersAreNoOperation()
{
	typedef imtrest::CRateLimitedServletComp Servlet;
	const QByteArrayList operations = {"Authorization", "UserToken"};

	// A subscription of a server client names Authorization in its extensions and headers only
	QJsonObject authorization;
	authorization.insert(QStringLiteral("Authorization"), QStringLiteral("token"));
	QJsonObject extensions;
	extensions.insert(QStringLiteral("authorization"), authorization);
	QJsonObject payload;
	payload.insert(QStringLiteral("data"), QStringLiteral("subscription OnUsersChanged { OnUsersChanged { id } }"));
	payload.insert(QStringLiteral("extensions"), extensions);
	QJsonObject headers;
	headers.insert(QStringLiteral("Authorization"), QStringLiteral("Bearer UserToken"));
	QJsonObject message;
	message.insert(QStringLiteral("type"), QStringLiteral("start"));
	message.insert(QStringLiteral("payload"), payload);
	message.insert(QStringLiteral("headers"), headers);
	const QByteArray subscriptionJson = QJsonDocument(message).toJson(QJsonDocument::Compact);
	QVERIFY(subscriptionJson.contains("Authorization"));
	QVERIFY(!Servlet::IsSensitive(subscriptionJson, operations));

	// The same message with a sign-in as its operation is sensitive
	payload.insert(QStringLiteral("data"), QStringLiteral("query { Authorization(input: {}) { token } }"));
	message.insert(QStringLiteral("payload"), payload);
	QVERIFY(Servlet::IsSensitive(QJsonDocument(message).toJson(QJsonDocument::Compact), operations));

	// A key of the request is no operation
	QVERIFY(!Servlet::IsSensitive("{\"Authorization\": \"x\", \"query\": \"{ GetUsers { id } }\"}", operations));
}


void CRateLimitTest::testTooManyRequestsBody()
{
	const QByteArray body = imtrest::CRateLimitedServletComp::CreateTooManyRequestsBody(42);

	QJsonParseError parseError;
	const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
	QCOMPARE(parseError.error, QJsonParseError::NoError);

	const QJsonArray errors = document.object().value(QStringLiteral("errors")).toArray();
	QCOMPARE(errors.size(), 1);

	const QJsonObject error = errors.at(0).toObject();
	QVERIFY(!error.value(QStringLiteral("message")).toString().isEmpty());

	const QJsonObject extensions = error.value(QStringLiteral("extensions")).toObject();
	QCOMPARE(extensions.value(QStringLiteral("code")).toString(), QStringLiteral("TOO_MANY_REQUESTS"));
	QCOMPARE(extensions.value(QStringLiteral("status")).toInt(), 429);
	QCOMPARE(extensions.value(QStringLiteral("retryAfter")).toInt(), 42);
}


void CRateLimitTest::testTooManyRequestsPage()
{
	typedef imtrest::CRateLimitedServletComp Servlet;

	QVERIFY(Servlet::IsPageRequested("text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8"));
	QVERIFY(Servlet::IsPageRequested("application/xml, TEXT/HTML;q=0.5"));
	QVERIFY(!Servlet::IsPageRequested(QByteArray()));
	QVERIFY(!Servlet::IsPageRequested("*/*"));
	QVERIFY(!Servlet::IsPageRequested("application/json"));

	const QByteArray page = Servlet::CreateTooManyRequestsPage(42);
	QVERIFY(page.startsWith("<!DOCTYPE html>"));
	QVERIFY(page.contains("Wait 42 seconds"));
}


I_ADD_TEST(CRateLimitTest);


