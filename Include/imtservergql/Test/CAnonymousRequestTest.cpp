// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CAnonymousRequestTest.h"


// Qt includes
#include <QtNetwork/QHostAddress>

// ACF includes
#include <icomp/CComponentBase.h>
#include <icomp/TSimComponentWrap.h>
#include <itest/CStandardTestExecutor.h>

// ImtCore includes
#include <imtauth/CUserInfo.h>
#include <imtbase/imtbase.h>
#include <imtgql/CGqlContext.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContextCreator.h>
#include <imtgql/IGqlRequestHandler.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/IRequestServlet.h>
#include <imtservergql/CAuthenticationGuardServletComp.h>
#include <imtservergql/CHttpGraphQLServletComp.h>


namespace
{


const QByteArray s_userToken = "token-of-a-user";


/**
	The token s_userToken stands for a user; without it the context is anonymous, as the
	authentication manager makes it for a request without credentials.
*/
class CLoginContextComp: public icomp::CComponentBase, virtual public imtgql::IGqlContextCreator
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CLoginContextComp)
		I_REGISTER_INTERFACE(imtgql::IGqlContextCreator);
	I_END_COMPONENT

	imtgql::IGqlContextUniquePtr CreateGqlContext(const imtgql::IGqlContext::Headers& headers, ContextCreationError& error) const override
	{
		error.status = CCS_OK;
		imtgql::IGqlContextUniquePtr contextPtr(new imtgql::CGqlContext);
		if (headers.value(imtbase::s_authenticationTokenHeaderId) == s_userToken){
			imtauth::CUserInfo user;
			contextPtr->SetUserId("user");
			contextPtr->SetUserInfo(&user);
		}

		return contextPtr;
	}

	imtgql::IGqlContextUniquePtr RenewGqlContext(const imtgql::IGqlContext::Headers& headers, bool /*isEstablished*/, AuthorizationState& state, ContextCreationError& error, QDateTime* /*sessionExpiresAtPtr*/) const override
	{
		state = AS_CONFIRMED;

		return CreateGqlContext(headers, error);
	}

	qint64 GetAuthorizationGeneration() const override
	{
		return 0;
	}
};


class CEchoHandlerComp: public icomp::CComponentBase, virtual public imtgql::IGqlRequestHandler
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CEchoHandlerComp)
		I_REGISTER_INTERFACE(imtgql::IGqlRequestHandler);
	I_END_COMPONENT

	bool IsRequestSupported(const imtgql::CGqlRequest& /*gqlRequest*/) const override
	{
		return true;
	}

	QJsonObject CreateResponse(const imtgql::CGqlRequest& gqlRequest, QString& /*errorMessage*/) const override
	{
		return QJsonObject{{"command", QString::fromUtf8(gqlRequest.GetCommandId())}};
	}
};


class CTestableGraphQlServletComp: public imtservergql::CHttpGraphQLServletComp
{
public:
	using CHttpGraphQLServletComp::OnPost;
};


class CFileServletComp: public icomp::CComponentBase, virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CFileServletComp)
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT

	mutable int requests = 0;

	bool IsCommandSupported(const QByteArray& commandId) const override
	{
		return commandId.startsWith("/Product/files/");
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		++requests;

		return imthttp::ConstResponsePtr(
					request.GetProtocolEngine().CreateResponse(request, imthttp::IProtocolEngine::SC_OK, "file", "text/plain").PopInterfacePtr());
	}
};


} // namespace


void CAnonymousRequestTest::GraphQlRequest_data()
{
	QTest::addColumn<bool>("isDenied");
	QTest::addColumn<QByteArray>("command");
	QTest::addColumn<QByteArray>("token");
	QTest::addColumn<QString>("remoteAddress");
	QTest::addColumn<int>("expectedStatus");

	const int ok = imthttp::IProtocolEngine::SC_OK;
	const int unauthorized = imthttp::IProtocolEngine::SC_UNAUTHORIZED;

	QTest::newRow("without the switch anonymous callers are served") << false << QByteArray("OpenSession") << QByteArray() << "192.168.0.10" << ok;
	QTest::newRow("anonymous caller refused") << true << QByteArray("OpenSession") << QByteArray() << "192.168.0.10" << unauthorized;
	QTest::newRow("unknown token is anonymous") << true << QByteArray("OpenSession") << QByteArray("other") << "192.168.0.10" << unauthorized;
	QTest::newRow("logged-in caller served") << true << QByteArray("OpenSession") << s_userToken << "192.168.0.10" << ok;
	QTest::newRow("login without login") << true << QByteArray("Authorization") << QByteArray() << "192.168.0.10" << ok;
	QTest::newRow("local command from this computer") << true << QByteArray("CreateSuperuser") << QByteArray() << "127.0.0.1" << ok;
	QTest::newRow("local command from this computer, IPv6") << true << QByteArray("CreateSuperuser") << QByteArray() << "::1" << ok;
	QTest::newRow("local command from another computer") << true << QByteArray("CreateSuperuser") << QByteArray() << "192.168.0.10" << unauthorized;
	QTest::newRow("local command without an address") << true << QByteArray("CreateSuperuser") << QByteArray() << QString() << unauthorized;
	QTest::newRow("local command of a logged-in caller") << true << QByteArray("CreateSuperuser") << s_userToken << "192.168.0.10" << ok;
}


void CAnonymousRequestTest::GraphQlRequest()
{
	QFETCH(bool, isDenied);
	QFETCH(QByteArray, command);
	QFETCH(QByteArray, token);
	QFETCH(QString, remoteAddress);
	QFETCH(int, expectedStatus);

	icomp::TSimSharedComponentPtr<CLoginContextComp> creator;
	creator->InitComponent();
	icomp::TSimSharedComponentPtr<CEchoHandlerComp> handler;
	handler->InitComponent();
	icomp::TSimSharedComponentPtr<CTestableGraphQlServletComp> servlet;
	servlet->SetRef("GqlContextCreator", creator);
	servlet->InsertMultiRef("GqlRequestHandler", handler);
	servlet->SetBoolAttr("DenyAnonymousRequests", isDenied);
	servlet->InsertMultiAttr("AnonymousCommandIds", QByteArray("Authorization"));
	servlet->InsertMultiAttr("LocalAnonymousCommandIds", QByteArray("CreateSuperuser"));
	servlet->InitComponent();

	imthttp::CHttpProtocolEngineComp engine;
	imthttp::CHttpRequest request(*servlet, engine);
	if (!remoteAddress.isEmpty()){
		request.SetRemoteAddress(QHostAddress(remoteAddress));
	}
	request.SetBody(QByteArray(R"({"query":"query )") + command + " { " + command + R"( { id } }"})");
	QMap<QByteArray, QByteArray> headers;
	if (!token.isEmpty()){
		headers.insert(imtbase::s_authenticationTokenHeaderId, token);
	}

	const imthttp::ConstResponsePtr response = servlet->OnPost({}, {}, headers, request);
	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), expectedStatus);
	if (expectedStatus == imthttp::IProtocolEngine::SC_OK){
		const QJsonObject data = QJsonDocument::fromJson(response->GetData()).object().value("data").toObject();
		QCOMPARE(data.value(QString::fromUtf8(command)).toObject().value("command").toString(), QString::fromUtf8(command));
	}
}


void CAnonymousRequestTest::GuardedRequest_data()
{
	QTest::addColumn<bool>("isDenied");
	QTest::addColumn<QByteArray>("token");
	QTest::addColumn<int>("expectedStatus");

	QTest::newRow("without the switch passed on") << false << QByteArray() << int(imthttp::IProtocolEngine::SC_OK);
	QTest::newRow("anonymous caller refused") << true << QByteArray() << int(imthttp::IProtocolEngine::SC_UNAUTHORIZED);
	QTest::newRow("unknown token is anonymous") << true << QByteArray("other") << int(imthttp::IProtocolEngine::SC_UNAUTHORIZED);
	QTest::newRow("logged-in caller passed on") << true << s_userToken << int(imthttp::IProtocolEngine::SC_OK);
}


void CAnonymousRequestTest::GuardedRequest()
{
	QFETCH(bool, isDenied);
	QFETCH(QByteArray, token);
	QFETCH(int, expectedStatus);

	icomp::TSimSharedComponentPtr<CLoginContextComp> creator;
	creator->InitComponent();
	icomp::TSimSharedComponentPtr<CFileServletComp> files;
	files->InitComponent();
	icomp::TSimSharedComponentPtr<imtservergql::CAuthenticationGuardServletComp> guard;
	guard->SetRef("Servlet", files);
	guard->SetRef("GqlContextCreator", creator);
	guard->SetBoolAttr("DenyAnonymousRequests", isDenied);
	guard->InitComponent();

	imthttp::CHttpProtocolEngineComp engine;
	imthttp::CHttpRequest request(*guard, engine);
	request.SetRemoteAddress(QHostAddress("192.168.0.10"));
	request.SetMethodType(imthttp::CHttpRequest::MethodType::MT_GET);
	request.SetCommandId("/Product/files/ServerLog");
	if (!token.isEmpty()){
		request.SetHeader(imtbase::s_authenticationTokenHeaderId, token);
	}

	const imthttp::ConstResponsePtr response = guard->ProcessRequest(request);
	QVERIFY(response.IsValid());
	QCOMPARE(response->GetStatusCode(), expectedStatus);
	QCOMPARE(files->requests, expectedStatus == imthttp::IProtocolEngine::SC_OK ? 1 : 0);
}


void CAnonymousRequestTest::GuardTakesTheCommandsOfItsServlet()
{
	icomp::TSimSharedComponentPtr<CFileServletComp> files;
	files->InitComponent();
	icomp::TSimSharedComponentPtr<imtservergql::CAuthenticationGuardServletComp> guard;
	guard->SetRef("Servlet", files);
	guard->InitComponent();

	QVERIFY(guard->IsCommandSupported("/Product/files/ServerLog"));
	QVERIFY(!guard->IsCommandSupported("/Product/graphql"));
}


I_ADD_TEST(CAnonymousRequestTest);


