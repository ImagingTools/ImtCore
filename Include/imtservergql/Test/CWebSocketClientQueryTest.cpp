// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CWebSocketClientQueryTest.h"


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QScopeGuard>
#include <QtWebSockets/QWebSocket>
#include <QtWebSockets/QWebSocketServer>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtclientgql/CWebSocketClientComp.h>
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imtgql/CGqlRequest.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/Test/TSimModelComponentPtr.h>


namespace
{


/**
	The client is closed before it is destroyed, an application does it when it quits.
*/
class CTestClientComp: public imtclientgql::CWebSocketClientComp
{
public:
	typedef imtclientgql::CWebSocketClientComp BaseClass;

	I_BEGIN_COMPONENT(CTestClientComp);
	I_END_COMPONENT;

	using BaseClass::Shutdown;
};


} // namespace


void CWebSocketClientQueryTest::ResultTest_data()
{
	typedef imtclientgql::IGqlClient Client;

	QTest::addColumn<QString>("answer");
	QTest::addColumn<int>("errorCategory");
	QTest::addColumn<int>("httpStatus");
	QTest::addColumn<QString>("message");

	QTest::newRow("success") << R"("payload":{"data":{"A":1}})" << int(Client::EC_NONE) << 0 << "";
	QTest::newRow("GraphQL error") << R"("payload":{"errors":[{"message":"No"}]})" << int(Client::EC_NONE) << 0 << "";
	QTest::newRow("unauthorized") << R"("status":401,"payload":{"errors":[{"message":"Unauthorized"}]})" << int(Client::EC_ACCESS_DENIED) << 401 << "Unauthorized";
	QTest::newRow("forbidden") << R"("status":403,"payload":{"errors":[{"message":"Closed"}]})" << int(Client::EC_ACCESS_DENIED) << 403 << "Closed";
	QTest::newRow("internal error") << R"("status":500,"payload":{})" << int(Client::EC_NETWORK) << 500 << "HTTP status 500";
}


void CWebSocketClientQueryTest::ResultTest()
{
	QFETCH(QString, answer);
	QFETCH(int, errorCategory);
	QFETCH(int, httpStatus);
	QFETCH(QString, message);

	QWebSocketServer server(QStringLiteral("Test"), QWebSocketServer::NonSecureMode);
	QVERIFY(server.listen(QHostAddress::LocalHost, 0));
	connect(&server, &QWebSocketServer::newConnection, &server, [&server, answer](){
		QWebSocket* socketPtr = server.nextPendingConnection();
		connect(socketPtr, &QWebSocket::textMessageReceived, socketPtr, [socketPtr, answer](const QString& text){
			const QJsonObject query = QJsonDocument::fromJson(text.toUtf8()).object();
			if (query["type"].toString() == "query"){
				socketPtr->sendTextMessage(QStringLiteral("{\"type\":\"query_data\",\"id\":\"") + query["id"].toString() + "\"," + answer + "}");
			}
		});
	});

	icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> engine;
	engine->InitComponent();
	TSimModelComponentPtr<imtcom::CServerConnectionInterfaceParamComp> connection;
	connection->SetIntAttr("DefaultWebSocketPort", server.serverPort());
	connection->InitComponent();
	connection->SetHost("127.0.0.1");

	icomp::TSimComponentWrap<CTestClientComp> client;
	client.SetRef("ProtocolEngine", engine);
	client.SetRef("ServerConnectionInterface", connection);
	client.InitComponent();
	const auto shutdown = qScopeGuard([&client](){ client.Shutdown(); });

	imtclientgql::IGqlClient* clientPtr = &client;
	const auto Send = [clientPtr](){
		return clientPtr->SendRequest(imtclientgql::IGqlClient::GqlRequestPtr(new imtgql::CGqlRequest(imtgql::IGqlRequest::RT_QUERY, "A")));
	};

	// The first requests can come before the connection
	imtclientgql::IGqlClient::GqlResult result;
	QTRY_VERIFY_WITH_TIMEOUT((result = Send()).errorMessage != "WebSocket request could not be sent", 5000);

	QCOMPARE(int(result.errorCategory), errorCategory);
	QCOMPARE(result.httpStatus, httpStatus);
	QCOMPARE(result.errorMessage, message);
	QCOMPARE(result.responsePtr.IsValid(), errorCategory == imtclientgql::IGqlClient::EC_NONE);
}


I_ADD_TEST(CWebSocketClientQueryTest);


