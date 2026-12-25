// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CWebSocketServerQueryTest.h"
#include "TSimModelComponentPtr.h"


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>
#include <QtNetwork/QTcpServer>
#include <QtWebSockets/QWebSocket>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CHttpRequest.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/CWebSocketServerComp.h>
#include <imthttp/IRequestServlet.h>


namespace
{


/**
	Servlet that keeps the HTTP requests of the queries until the test answers them, as the workers do. It is called in the threads of
	the connections.
*/
class CQueryServletComp: public icomp::CComponentBase, virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CQueryServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	~CQueryServletComp()
	{
		qDeleteAll(m_requests);
	}

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		if (dynamic_cast<const imthttp::CHttpRequest*>(&request) == nullptr){
			return {};
		}

		QMutexLocker locker(&m_mutex);

		m_requests.append(&request);

		return isAnsweredAtOnce ? CreateResponse(request, imthttp::IProtocolEngine::SC_OK, request.GetBody()) : imthttp::ConstResponsePtr();
	}

	static imthttp::ConstResponsePtr CreateResponse(const imthttp::IRequest& request, int statusCode, const QByteArray& body)
	{
		return imthttp::ConstResponsePtr(request.GetProtocolEngine().CreateResponse(request, statusCode, body, QByteArray()).PopInterfacePtr());
	}

	/** Get the request with the given body, the requests of two clients come in any order. */
	const imthttp::IRequest* FindRequest(const QByteArray& body) const
	{
		QMutexLocker locker(&m_mutex);

		for (const imthttp::IRequest* requestPtr: m_requests){
			if (requestPtr->GetBody() == body){
				return requestPtr;
			}
		}

		return nullptr;
	}

	bool isAnsweredAtOnce = false;

private:
	mutable QMutex m_mutex;
	mutable QList<const imthttp::IRequest*> m_requests;
};


struct SServer
{
	SServer()
	{
		QTcpServer freePort;
		if (freePort.listen(QHostAddress::LocalHost, 0)){
			port = freePort.serverPort();
		}
		freePort.close();

		engine->InitComponent();
		httpEngine->InitComponent();
		servlet->InitComponent();
		connection->SetIntAttr("DefaultWebSocketPort", port);
		connection->InitComponent();

		server.SetBoolAttr("StartServerOnCreate", true);
		server.SetIdAttr("ProductId", "Test");
		server.SetRef("ProtocolEngine", engine);
		server.SetRef("HttpProtocolEngine", httpEngine);
		server.SetRef("RequestServerHandler", servlet);
		server.SetRef("WebServerConnectionInterface", connection);
		server.InitComponent();
	}

	/** Answer the query with the given body as a worker does. */
	bool Answer(const QByteArray& queryBody, int statusCode, const QByteArray& responseBody)
	{
		const imthttp::IRequest* requestPtr = servlet->FindRequest(queryBody);
		if (requestPtr == nullptr){
			return false;
		}

		imthttp::ConstResponsePtr responsePtr = CQueryServletComp::CreateResponse(*requestPtr, statusCode, responseBody);

		return server.SendResponse(requestPtr->GetRequestId(), responsePtr);
	}

	int port = 0;
	icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> engine;
	icomp::TSimSharedComponentPtr<imthttp::CHttpProtocolEngineComp> httpEngine;
	icomp::TSimSharedComponentPtr<CQueryServletComp> servlet;
	TSimModelComponentPtr<imtcom::CServerConnectionInterfaceParamComp> connection;
	icomp::TSimComponentWrap<imthttp::CWebSocketServerComp> server;
};


struct SClient
{
	explicit SClient(const SServer& server)
	{
		QObject::connect(&socket, &QWebSocket::textMessageReceived, &socket, [this](const QString& message){
			// Not the keep-alive of the server
			if (!message.contains(QStringLiteral("\"ka\""))){
				messages.append(message);
			}
		});
		socket.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	}

	bool IsConnected() const
	{
		return socket.state() == QAbstractSocket::ConnectedState;
	}

	void SendQuery(const QString& queryId, const QString& body, const QJsonObject& headers = QJsonObject())
	{
		QJsonObject query;
		query.insert(QStringLiteral("type"), QStringLiteral("query"));
		if (!queryId.isEmpty()){
			query.insert(QStringLiteral("id"), queryId);
		}
		query.insert(QStringLiteral("headers"), headers);
		query.insert(QStringLiteral("payload"), QJsonObject{{QStringLiteral("data"), body}});

		socket.sendTextMessage(QString::fromUtf8(QJsonDocument(query).toJson(QJsonDocument::Compact)));
	}

	QJsonObject GetAnswer() const
	{
		return messages.isEmpty() ? QJsonObject() : QJsonDocument::fromJson(messages.first().toUtf8()).object();
	}

	QWebSocket socket;
	QStringList messages;
};


} // namespace


// The ID of a query is chosen by the client: each of two clients with the same one gets the answer to its own query
void CWebSocketServerQueryTest::SameQueryIdOfTwoClientsTest()
{
	SServer server;
	SClient first(server);
	SClient second(server);
	QTRY_VERIFY_WITH_TIMEOUT(first.IsConnected() && second.IsConnected(), 5000);

	first.SendQuery("same", "first");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("first") != nullptr, 5000);
	second.SendQuery("same", "second");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("second") != nullptr, 5000);

	QVERIFY(server.Answer("first", imthttp::IProtocolEngine::SC_OK, "{\"data\":1}"));
	QVERIFY(server.Answer("second", imthttp::IProtocolEngine::SC_OK, "{\"data\":2}"));
	QTRY_VERIFY_WITH_TIMEOUT(!first.messages.isEmpty() && !second.messages.isEmpty(), 5000);

	QCOMPARE(first.messages.size(), 1);
	QCOMPARE(second.messages.size(), 1);
	QCOMPARE(first.GetAnswer()["id"].toString(), QString("same"));
	QCOMPARE(first.GetAnswer()["payload"].toObject()["data"].toInt(), 1);
	QCOMPARE(second.GetAnswer()["payload"].toObject()["data"].toInt(), 2);
}


void CWebSocketServerQueryTest::QueryIsAnsweredOnceTest()
{
	SServer server;
	SClient client(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), 5000);
	client.SendQuery("id", "query");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("query") != nullptr, 5000);

	QVERIFY(server.Answer("query", imthttp::IProtocolEngine::SC_OK, "{}"));
	QVERIFY(!server.Answer("query", imthttp::IProtocolEngine::SC_OK, "{}"));
}


void CWebSocketServerQueryTest::QueryIdIsEscapedTest()
{
	SServer server;
	SClient client(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), 5000);

	const QString queryId = QStringLiteral("a\"b\\n\u00e4");
	client.SendQuery(queryId, "query");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("query") != nullptr, 5000);
	QVERIFY(server.Answer("query", imthttp::IProtocolEngine::SC_OK, "{\"data\":1}"));
	QTRY_VERIFY_WITH_TIMEOUT(!client.messages.isEmpty(), 5000);

	QCOMPARE(client.GetAnswer()["type"].toString(), QString("query_data"));
	QCOMPARE(client.GetAnswer()["id"].toString(), queryId);
	QCOMPARE(client.GetAnswer()["payload"].toObject()["data"].toInt(), 1);
	QVERIFY(!client.GetAnswer().contains("status"));
}


// A query without ID cannot take the answer of another query by a header with its ID
void CWebSocketServerQueryTest::QueryWithoutIdTakesNoAnswerTest()
{
	SServer server;
	SClient client(server);
	SClient other(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected() && other.IsConnected(), 5000);

	client.SendQuery("id", "query");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("query") != nullptr, 5000);
	other.SendQuery(QString(), "other", QJsonObject{{"id", "id"}});
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("other") != nullptr, 5000);

	QVERIFY(!server.Answer("other", imthttp::IProtocolEngine::SC_OK, "{\"data\":2}"));
	QVERIFY(server.Answer("query", imthttp::IProtocolEngine::SC_OK, "{\"data\":1}"));
	QTRY_VERIFY_WITH_TIMEOUT(!client.messages.isEmpty(), 5000);
	QCOMPARE(client.messages.size(), 1);
	QCOMPARE(client.GetAnswer()["payload"].toObject()["data"].toInt(), 1);
	QVERIFY(other.messages.isEmpty());
}


void CWebSocketServerQueryTest::FailureWithoutBodyTest()
{
	SServer server;
	SClient client(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), 5000);
	client.SendQuery("id", "query");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("query") != nullptr, 5000);

	QVERIFY(server.Answer("query", imthttp::IProtocolEngine::SC_UNAUTHORIZED, QByteArray()));
	QTRY_VERIFY_WITH_TIMEOUT(!client.messages.isEmpty(), 5000);
	QCOMPARE(client.GetAnswer()["status"].toInt(), 401);
	QCOMPARE(client.GetAnswer()["payload"].toObject()["errors"].toArray().at(0).toObject()["message"].toString(), QString("Unauthorized"));
}


void CWebSocketServerQueryTest::FailureWithGraphQlErrorTest()
{
	SServer server;
	SClient client(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), 5000);
	client.SendQuery("id", "query");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("query") != nullptr, 5000);

	QVERIFY(server.Answer("query", imthttp::IProtocolEngine::SC_FORBIDDEN, "{\"errors\":[{\"message\":\"Own text\"}]}"));
	QTRY_VERIFY_WITH_TIMEOUT(!client.messages.isEmpty(), 5000);
	QCOMPARE(client.GetAnswer()["status"].toInt(), 403);
	QCOMPARE(client.GetAnswer()["payload"].toObject()["errors"].toArray().at(0).toObject()["message"].toString(), QString("Own text"));
}


// A handler that returns the response itself: the query is answered once and with the same envelope
void CWebSocketServerQueryTest::AnswerWithoutWorkerTest()
{
	SServer server;
	server.servlet->isAnsweredAtOnce = true;
	SClient client(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), 5000);

	client.SendQuery("id", "{\"data\":3}");
	QTRY_VERIFY_WITH_TIMEOUT(!client.messages.isEmpty(), 5000);
	QCOMPARE(client.GetAnswer()["id"].toString(), QString("id"));
	QCOMPARE(client.GetAnswer()["payload"].toObject()["data"].toInt(), 3);
	QVERIFY(!server.Answer("{\"data\":3}", imthttp::IProtocolEngine::SC_OK, "{}"));
}


// The client is gone before its query is answered, the other clients are served
void CWebSocketServerQueryTest::DisconnectedClientTest()
{
	SServer server;
	SClient other(server);
	{
		SClient client(server);
		QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected() && other.IsConnected(), 5000);
		client.SendQuery("id", "query");
		QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("query") != nullptr, 5000);
		client.socket.close();
		QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::UnconnectedState, 5000);
	}
	QTRY_VERIFY_WITH_TIMEOUT(!server.Answer("query", imthttp::IProtocolEngine::SC_OK, "{}"), 5000);

	other.SendQuery("id", "other");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->FindRequest("other") != nullptr, 5000);
	QVERIFY(server.Answer("other", imthttp::IProtocolEngine::SC_OK, "{}"));
	QTRY_COMPARE_WITH_TIMEOUT(other.messages.size(), 1, 5000);
}


I_ADD_TEST(CWebSocketServerQueryTest);


