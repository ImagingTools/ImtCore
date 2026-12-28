// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CWebSocketServerPortTest.h"
#include "SslTestComponents.h"
#include "TSimModelComponentPtr.h"


// STL includes
#include <atomic>
#include <memory>

// Qt includes
#include <QtCore/QMutex>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtWebSockets/QWebSocket>
#include <QtWebSockets/QWebSocketServer>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/CWebSocketServerComp.h>
#include <imthttp/CWebSocketThread.h>
#include <imthttp/IRequestServlet.h>


namespace
{


/**
	Servlet that keeps the subscriptions as a publisher does: the request of a subscription tells it when it is destroyed. It is called in
	the threads of the connections.
*/
class CSubscriptionServletComp:
			public icomp::CComponentBase,
			virtual public imthttp::IRequestServlet,
			virtual public imthttp::IRequestEventHandler
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSubscriptionServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	mutable std::atomic<int> subscriptionCount{0};
	std::atomic<int> releasedCount{0};

	/**
		The connections of the subscriptions, in the order of the subscriptions.
	*/
	QByteArrayList GetConnectionIds() const
	{
		QMutexLocker locker(&m_mutex);

		return m_connectionIds;
	}

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		const imthttp::CWebSocketRequest* webSocketRequestPtr = dynamic_cast<const imthttp::CWebSocketRequest*>(&request);
		if ((webSocketRequestPtr != nullptr) && (webSocketRequestPtr->GetMethodType() == imthttp::CWebSocketRequest::MT_START)){
			const_cast<imthttp::CWebSocketRequest*>(webSocketRequestPtr)->RegisterRequestEventHandler(const_cast<CSubscriptionServletComp*>(this));

			{
				QMutexLocker locker(&m_mutex);

				m_connectionIds << webSocketRequestPtr->GetConnectionId();
			}

			++subscriptionCount;
		}

		return {};
	}

	// reimplemented (imthttp::IRequestEventHandler)
	void OnRequestDestroyed(imthttp::IRequest* /*request*/) override
	{
		++releasedCount;
	}

private:
	mutable QMutex m_mutex;
	mutable QByteArrayList m_connectionIds;
};


typedef icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> Engine;
typedef icomp::TSimSharedComponentPtr<CSubscriptionServletComp> Servlet;
// A model, as the package of the component makes it: the server follows the changes of its port
typedef TSimModelComponentPtr<imtcom::CServerConnectionInterfaceParamComp> Connection;
typedef TSimModelComponentPtr<CTestSslParamsComp> SslParams;
typedef icomp::TSimSharedComponentPtr<CTestSslManagerComp> SslManager;
typedef icomp::TSimComponentWrap<imthttp::CWebSocketServerComp> WebSocketServer;


int FindFreePort()
{
	QTcpServer server;
	if (!server.listen(QHostAddress::LocalHost, 0)){
		return 0;
	}

	return server.serverPort();
}


bool IsAccepted(int port)
{
	QTcpSocket socket;
	socket.connectToHost(QHostAddress::LocalHost, quint16(port));

	return socket.waitForConnected(5000);
}


/**
	The server of the real components, created as the container of the components does: the attributes and the references are set, then
	the components are created. The members are destroyed in the reverse order, so the server goes first.
*/
struct SServer
{
	/**
		\param initialPort		the port of the server on creation, a free one if 0.
		\param hasSslSettings	the server gets the SSL settings (a model) and their manager.
		\param isSecure			the SSL settings ask for the encryption.
	*/
	explicit SServer(bool startOnCreate = true, int initialPort = 0, bool hasSslSettings = false, bool isSecure = false)
	{
		port = (initialPort != 0) ? initialPort : FindFreePort();

		engine->InitComponent();
		servlet->InitComponent();

		// The HTTP port is of another server, as in an application with both servers
		connection->SetIntAttr("DefaultHttpPort", FindFreePort());
		connection->SetIntAttr("DefaultWebSocketPort", port);
		connection->InitComponent();

		if (hasSslSettings){
			sslParams->enableParam.SetEnabled(isSecure);
			sslParams->InitComponent();
			sslManager->InitComponent();

			server.SetRef("SslConfiguration", sslParams);
			server.SetRef("SslConfigurationManager", sslManager);
		}

		server.SetBoolAttr("StartServerOnCreate", startOnCreate);
		server.SetRef("ProtocolEngine", engine);
		server.SetRef("RequestServerHandler", servlet);
		server.SetRef("WebServerConnectionInterface", connection);
		server.InitComponent();
	}

	/**
		The workers of the connections that still run.
	*/
	int GetRunningWorkerCount() const
	{
		int retVal = 0;
		for (const imthttp::CWebSocketThread* threadPtr : server.findChildren<imthttp::CWebSocketThread*>()){
			if (threadPtr->isRunning()){
				++retVal;
			}
		}

		return retVal;
	}

	bool IsListening() const
	{
		const imtcom::IServer* serverPtr = &server;

		return (port != 0) && (serverPtr->GetServerStatus() == imtcom::IServer::SS_LISTENING);
	}

	int port = 0;
	Engine engine;
	Servlet servlet;
	Connection connection;
	SslParams sslParams;
	SslManager sslManager;
	WebSocketServer server;
};


/**
	A client of the server that keeps the requests it gets.
*/
struct SClient
{
	explicit SClient(int port)
	{
		QObject::connect(&socket, &QWebSocket::textMessageReceived, &socket, [this](const QString& message){
			messages << message;
		});

		socket.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(port)));
	}

	void Init(const QByteArray& clientId)
	{
		socket.sendTextMessage(QStringLiteral(R"({"type": "connection_init", "clientid": "%1"})").arg(QString::fromUtf8(clientId)));
	}

	void Subscribe(const QByteArray& requestId)
	{
		socket.sendTextMessage(QStringLiteral(R"({"type": "start", "id": "%1"})").arg(QString::fromUtf8(requestId)));
	}

	bool HasRequest(const QString& requestId) const
	{
		return !messages.filter(requestId).isEmpty();
	}

	bool HasResponse(const QString& data) const
	{
		return !messages.filter(data).isEmpty();
	}

	QStringList messages;
	QWebSocket socket;
};


bool SendServerRequest(SServer& server, const QByteArray& clientId, const QByteArray& requestId = QByteArrayLiteral("probe"))
{
	std::unique_ptr<imthttp::CWebSocketRequest> webSocketRequestPtr(new imthttp::CWebSocketRequest(*server.engine));
	webSocketRequestPtr->SetBody(R"({"type": "start", "id": ")" + requestId + R"("})");

	imthttp::ConstRequestPtr requestPtr(webSocketRequestPtr.release());
	const imthttp::IResponseDispatcher& dispatcher = server.server;

	return dispatcher.SendRequest(clientId, requestPtr);
}


/**
	Answer the subscription as a publisher does. Without the connection-ID the response is sent by the request ID only.
*/
bool SendServerResponse(SServer& server, const QByteArray& requestId, const QByteArray& connectionId, const QByteArray& data)
{
	imthttp::CWebSocketRequest request(*server.engine);
	request.SetBody(R"({"type": "start", "id": ")" + requestId + R"("})");
	request.SetConnectionId(connectionId);

	imthttp::ConstResponsePtr responsePtr(request.GetProtocolEngine().CreateResponse(
				request,
				imthttp::IProtocolEngine::SC_OK,
				data,
				QByteArrayLiteral("application/json; charset=utf-8")).PopInterfacePtr());
	const imthttp::IResponseDispatcher& dispatcher = server.server;

	return connectionId.isEmpty() ? dispatcher.SendResponse(requestId, responsePtr) : dispatcher.SendResponseToRequest(request, responsePtr);
}


} // namespace


// A new WebSocket port of the connection interface moves the running server: the old port is closed, the new one accepts
void CWebSocketServerPortTest::PortChangeMovesServerTest()
{
	SServer server;
	QVERIFY(server.IsListening());
	QVERIFY(IsAccepted(server.port));

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);

	QVERIFY(server.IsListening());
	QVERIFY(IsAccepted(newPort));
	QVERIFY(!IsAccepted(server.port));
}


// A port that another program listens on cannot be taken: the server stays on its port
void CWebSocketServerPortTest::BusyPortKeepsServerTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QTcpServer otherProgram;
	QVERIFY(otherProgram.listen(QHostAddress::Any, 0));
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, otherProgram.serverPort());

	QVERIFY(server.IsListening());
	QVERIFY(IsAccepted(server.port));
}


// The HTTP port is not the port of the WebSocket server: its change leaves the server and its connections alone
void CWebSocketServerPortTest::OtherPortChangeKeepsServerTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QTcpSocket client;
	client.connectToHost(QHostAddress::LocalHost, quint16(server.port));
	QVERIFY(client.waitForConnected(5000));

	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_HTTP, FindFreePort());

	QVERIFY(server.IsListening());
	QVERIFY(IsAccepted(server.port));
	QVERIFY(!client.waitForDisconnected(300));
}


// A client connected before the port changes stays connected and is served by its worker: when it disconnects the worker finishes as
// usual
void CWebSocketServerPortTest::PortChangeKeepsConnectionsTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 1, 5000);

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);
	QVERIFY(IsAccepted(newPort));

	QTest::qWait(300);
	QCOMPARE(client.state(), QAbstractSocket::ConnectedState);
	QCOMPARE(server.GetRunningWorkerCount(), 1);

	client.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 0, 5000);
}


// The server stopped by StopServer stays stopped when the port changes
void CWebSocketServerPortTest::StoppedServerStaysStoppedTest()
{
	SServer server;
	imtcom::IServer* serverPtr = &server.server;
	QVERIFY(serverPtr->StopServer());

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);
	QCoreApplication::processEvents();

	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);
	QVERIFY(!IsAccepted(newPort));
}


// The server that is not started on creation but by StartServer takes a new port as well
void CWebSocketServerPortTest::StartedServerMovesTest()
{
	SServer server(false);
	imtcom::IServer* serverPtr = &server.server;
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);
	QVERIFY(serverPtr->StartServer());
	QVERIFY(server.IsListening());

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);

	QVERIFY(IsAccepted(newPort));
	QVERIFY(!IsAccepted(server.port));
}


// The port is busy when the server is created, it cannot listen: on the free port that the connection interface gets later it serves
// its clients
void CWebSocketServerPortTest::BusyStartPortThenFreePortServesClientsTest()
{
	QTcpServer otherProgram;
	QVERIFY(otherProgram.listen(QHostAddress::Any, 0));

	SServer server(true, otherProgram.serverPort());
	const imtcom::IServer* serverPtr = &server.server;
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_LISTENING);

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(newPort)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 1, 5000);

	client.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 0, 5000);
}


// The port of the system (0) is not followed: the server would listen on another port on each notification
void CWebSocketServerPortTest::SystemPortKeepsServerTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, 0);

	QVERIFY(server.IsListening());
	QVERIFY(IsAccepted(server.port));
}


// The server that is asked to be secure and cannot be (a certificate is missing) is not started: the clients would send their data as
// plain text. A later move to another port does not start it either
void CWebSocketServerPortTest::RefusedEncryptionDoesNotStartServerTest()
{
	SServer server(true, 0, true, true);
	const imtcom::IServer* serverPtr = &server.server;
	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);
	QVERIFY(!IsAccepted(server.port));

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);

	QCOMPARE(serverPtr->GetServerStatus(), imtcom::IServer::SS_NOT_STARTED);
	QVERIFY(!IsAccepted(newPort));
}


// The SSL settings that are loaded again unchanged keep the connections: only a change of the encryption closes them
void CWebSocketServerPortTest::UnchangedSslSettingsKeepConnectionsTest()
{
	SServer server(true, 0, true, false);
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);

	{
		istd::CChangeNotifier notifier(&*server.sslParams);
	}

	QTest::qWait(300);
	QCOMPARE(client.state(), QAbstractSocket::ConnectedState);
	QVERIFY(server.IsListening());

	client.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 0, 5000);
}


// The threads of the connections use the references of the server: they are stopped when the component is destroyed, also while clients
// are connected
void CWebSocketServerPortTest::ConnectionThreadsStopWhenComponentIsDestroyedTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 1, 5000);

	server.server.SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);

	QCOMPARE(server.GetRunningWorkerCount(), 0);
}


// The server that does not listen (its port could not be taken, nor the previous one again) keeps the connections when the SSL settings
// are loaded again unchanged: its port is tried again only when it is set again
void CWebSocketServerPortTest::UnchangedSslSettingsKeepConnectionsOfNotListeningServerTest()
{
	SServer server(true, 0, true, false);
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 1, 5000);

	// The state after a move to a busy port, when the previous port is taken meanwhile as well
	QWebSocketServer* webSocketServerPtr = server.server.findChild<QWebSocketServer*>();
	QVERIFY(webSocketServerPtr != nullptr);
	webSocketServerPtr->close();
	QVERIFY(!server.IsListening());

	{
		istd::CChangeNotifier notifier(&*server.sslParams);
	}

	QTest::qWait(300);
	QCOMPARE(client.state(), QAbstractSocket::ConnectedState);
	QVERIFY(!server.IsListening());

	client.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 0, 5000);
}


// The subscriptions of a client that is connected when the server is destroyed are released with the threads of the connections: their
// publishers forget them
void CWebSocketServerPortTest::SubscriptionsAreReleasedWhenComponentIsDestroyedTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);

	client.sendTextMessage(QStringLiteral(R"({"type": "start", "id": "subscription"})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);

	server.server.SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);

	QCOMPARE(server.servlet->releasedCount.load(), 1);
}


// Another connection that names the ID of a connected client does not get the requests for it
void CWebSocketServerPortTest::ClientIdOfConnectedClientIsNotTakenTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	SClient client(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::ConnectedState, 5000);
	client.Init("agent");
	QTRY_VERIFY_WITH_TIMEOUT(SendServerRequest(server, "agent"), 5000);

	// The messages of a connection are processed in their order: with the subscription the ID is processed as well
	SClient intruder(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(intruder.socket.state(), QAbstractSocket::ConnectedState, 5000);
	intruder.Init("agent");
	intruder.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);

	QVERIFY(SendServerRequest(server, "agent", "server-request"));
	QTRY_VERIFY_WITH_TIMEOUT(client.HasRequest("server-request"), 5000);
	QVERIFY(!intruder.HasRequest("server-request"));

	// It stays connected, an application started twice names the same ID
	QCOMPARE(intruder.socket.state(), QAbstractSocket::ConnectedState);
}


// The ID of a subscription is chosen by its client: it does not name the client that gets the requests of the server
void CWebSocketServerPortTest::RequestIdDoesNotTakeClientIdTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	SClient intruder(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(intruder.socket.state(), QAbstractSocket::ConnectedState, 5000);
	intruder.Subscribe("agent");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);
	QVERIFY(!SendServerRequest(server, "agent"));

	SClient client(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::ConnectedState, 5000);
	client.Init("agent");
	QTRY_VERIFY_WITH_TIMEOUT(SendServerRequest(server, "agent"), 5000);

	intruder.Subscribe("agent");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 2, 5000);
	QVERIFY(SendServerRequest(server, "agent", "server-request"));
	QTRY_VERIFY_WITH_TIMEOUT(client.HasRequest("server-request"), 5000);
	QVERIFY(!intruder.HasRequest("server-request"));
}


// The connection that was refused an ID is closed when the ID is free: its client connects again and has the ID then
void CWebSocketServerPortTest::ClientIdIsFreeAfterDisconnectionTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	SClient first(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(first.socket.state(), QAbstractSocket::ConnectedState, 5000);
	first.Init("agent");
	QTRY_VERIFY_WITH_TIMEOUT(SendServerRequest(server, "agent"), 5000);

	SClient second(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(second.socket.state(), QAbstractSocket::ConnectedState, 5000);
	second.Init("agent");
	second.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);

	first.socket.close();
	QTRY_COMPARE_WITH_TIMEOUT(second.socket.state(), QAbstractSocket::UnconnectedState, 5000);
	QVERIFY(!SendServerRequest(server, "agent"));

	SClient again(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(again.socket.state(), QAbstractSocket::ConnectedState, 5000);
	again.Init("agent");
	QTRY_VERIFY_WITH_TIMEOUT(SendServerRequest(server, "agent"), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(again.HasRequest("probe"), 5000);
}


// A connection does not collect the IDs of clients that are not connected yet
void CWebSocketServerPortTest::ConnectionHasOneClientIdTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	SClient client(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::ConnectedState, 5000);
	client.Init("first");
	client.Init("second");
	client.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);

	QVERIFY(SendServerRequest(server, "first"));
	QVERIFY(!SendServerRequest(server, "second"));
}


// The clients choose the IDs of their requests, so two of them can use the same one: each gets its own responses
void CWebSocketServerPortTest::SameRequestIdOfTwoClientsIsAnsweredToEachTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	SClient first(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(first.socket.state(), QAbstractSocket::ConnectedState, 5000);
	first.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);

	SClient second(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(second.socket.state(), QAbstractSocket::ConnectedState, 5000);
	second.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 2, 5000);

	const QByteArrayList connectionIds = server.servlet->GetConnectionIds();
	QCOMPARE(connectionIds.size(), 2);
	QVERIFY(connectionIds[0] != connectionIds[1]);

	QVERIFY(SendServerResponse(server, "subscription", connectionIds[0], "for-first"));
	QVERIFY(SendServerResponse(server, "subscription", connectionIds[1], "for-second"));
	QTRY_VERIFY_WITH_TIMEOUT(first.HasResponse("for-first"), 5000);
	QTRY_VERIFY_WITH_TIMEOUT(second.HasResponse("for-second"), 5000);
	QVERIFY(!first.HasResponse("for-second"));
	QVERIFY(!second.HasResponse("for-first"));
}


// A response that is sent by the request ID only goes to the client that has used the ID first, until it disconnects
void CWebSocketServerPortTest::RequestIdOfConnectedClientIsNotTakenTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	SClient client(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::ConnectedState, 5000);
	client.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);

	SClient intruder(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(intruder.socket.state(), QAbstractSocket::ConnectedState, 5000);
	intruder.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 2, 5000);

	QVERIFY(SendServerResponse(server, "subscription", QByteArray(), "for-client"));
	QTRY_VERIFY_WITH_TIMEOUT(client.HasResponse("for-client"), 5000);
	QVERIFY(!intruder.HasResponse("for-client"));

	client.socket.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 1, 5000);
	QVERIFY(SendServerResponse(server, "subscription", QByteArray(), "for-next"));
	QTRY_VERIFY_WITH_TIMEOUT(intruder.HasResponse("for-next"), 5000);
}


// The worker of a closed connection serves the next client: a response to the closed connection does not reach that client
void CWebSocketServerPortTest::LateResponseDoesNotReachNextClientTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	SClient first(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(first.socket.state(), QAbstractSocket::ConnectedState, 5000);
	first.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);
	first.socket.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetRunningWorkerCount(), 0, 5000);

	SClient second(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(second.socket.state(), QAbstractSocket::ConnectedState, 5000);
	second.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 2, 5000);
	QCOMPARE(server.server.findChildren<imthttp::CWebSocketThread*>().size(), 1);

	const QByteArrayList connectionIds = server.servlet->GetConnectionIds();
	QCOMPARE(connectionIds.size(), 2);
	QVERIFY(!SendServerResponse(server, "subscription", connectionIds[0], "for-first"));

	// Sent later, so the earlier one would have come before it
	QVERIFY(SendServerResponse(server, "subscription", connectionIds[1], "for-second"));
	QTRY_VERIFY_WITH_TIMEOUT(second.HasResponse("for-second"), 5000);
	QVERIFY(!second.HasResponse("for-first"));
}


I_ADD_TEST(CWebSocketServerPortTest);


