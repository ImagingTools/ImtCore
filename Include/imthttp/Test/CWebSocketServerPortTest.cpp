// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CWebSocketServerPortTest.h"
#include "SslTestComponents.h"
#include "TSimModelComponentPtr.h"


// STL includes
#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>

// Qt includes
#include <QtCore/QHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>
#include <QtCore/QSemaphore>
#include <QtCore/QSet>
#include <QtCore/QThread>
#include <QtNetwork/QHostAddress>
#include <QtNetwork/QTcpServer>
#include <QtNetwork/QTcpSocket>
#include <QtWebSockets/QWebSocket>
#include <QtWebSockets/QWebSocketServer>

// ACF includes
#include <icomp/TSimComponentWrap.h>
#include <icomp/TSimComponentsFactory.h>
#include <istd/CChangeNotifier.h>

// ImtCore includes
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imthttp/CHttpProtocolEngineComp.h>
#include <imthttp/CHttpResponse.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/CWebSocketServerComp.h>
#include <imthttp/CWorkerManagerComp.h>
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

	int processingTimeMs = 0;
	mutable int maxRunningCount = 0;
	mutable QSet<Qt::HANDLE> threadIds;
	mutable QHash<QByteArray, QByteArrayList> requestIds; // Connection-ID -> the IDs of its messages in the order of the processing
	mutable QHash<QByteArray, const imthttp::IRequest*> subscriptionRequests; // Payload of the subscription -> its request
	mutable QSemaphore answerSemaphore;
	mutable std::atomic<bool> isAnswered{false};

	int GetRequestCount() const
	{
		QMutexLocker locker(&m_mutex);

		int retVal = 0;
		for (const QByteArrayList& ids : std::as_const(requestIds)){
			retVal += int(ids.size());
		}

		return retVal;
	}

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		const imthttp::CWebSocketRequest* webSocketRequestPtr = dynamic_cast<const imthttp::CWebSocketRequest*>(&request);
		if (webSocketRequestPtr != nullptr){
			const int runningCount = ++m_runningCount;

			QMutexLocker locker(&m_mutex);

			maxRunningCount = qMax(maxRunningCount, runningCount);
			threadIds.insert(QThread::currentThreadId());
			requestIds[webSocketRequestPtr->GetConnectionId()].append(webSocketRequestPtr->GetQueryId());

			locker.unlock();

			if (webSocketRequestPtr->GetMethodType() == imthttp::CWebSocketRequest::MT_QUERY_DATA){
				answerSemaphore.release();
			}
			else if (webSocketRequestPtr->GetQueryId() == "waiting"){
				isAnswered = answerSemaphore.tryAcquire(1, 5000);
			}
			else{
				QThread::msleep(processingTimeMs);
			}

			--m_runningCount;
		}

		if ((webSocketRequestPtr != nullptr) && (webSocketRequestPtr->GetMethodType() == imthttp::CWebSocketRequest::MT_START)){
			const_cast<imthttp::CWebSocketRequest*>(webSocketRequestPtr)->RegisterRequestEventHandler(const_cast<CSubscriptionServletComp*>(this));

			{
				QMutexLocker locker(&m_mutex);

				subscriptionRequests.insert(QJsonDocument::fromJson(request.GetBody()).object().value("payload").toString().toUtf8(), &request);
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
	mutable std::atomic<int> m_runningCount{0};
};


/**
	Servlet of a worker: it answers a query with the text of the query. "fail" gets no response, "slow" gets it after a while.
*/
class CQueryServletComp: public icomp::CComponentBase, virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CQueryServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	static std::atomic<int> s_startedCount;
	static std::atomic<int> s_finishedCount;

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		++s_startedCount;

		const QByteArray body = request.GetBody();
		if (body == "slow"){
			QThread::msleep(500);
		}

		++s_finishedCount;

		if (body == "fail"){
			return {};
		}

		return imthttp::ConstResponsePtr(new imthttp::CHttpResponse(imthttp::IProtocolEngine::SC_OK, "{\"text\":\"" + body + "\"}", "application/json", request.GetProtocolEngine()));
	}
};


std::atomic<int> CQueryServletComp::s_startedCount{0};
std::atomic<int> CQueryServletComp::s_finishedCount{0};


/**
	Servlet that hands a request over to the manager of the workers and returns no response, as CWebSocketServletComp does.
*/
class CWorkerServletComp: public icomp::CComponentBase, virtual public imthttp::IRequestServlet
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CWorkerServletComp);
		I_REGISTER_INTERFACE(imthttp::IRequestServlet);
	I_END_COMPONENT;

	const imthttp::IRequestServlet* workerManagerPtr = nullptr;

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		// Only the queries have a request of HTTP
		if ((workerManagerPtr != nullptr) && (dynamic_cast<const imthttp::CWebSocketRequest*>(&request) == nullptr)){
			workerManagerPtr->ProcessRequest(request);
		}

		return {};
	}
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
	explicit SServer(bool startOnCreate = true, int initialPort = 0, bool hasSslSettings = false, bool isSecure = false, int messageThreadsLimit = 32)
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
		server.SetRef("RequestClientHandler", servlet);
		server.SetIntAttr("MessageThreadsLimit", messageThreadsLimit);
		server.SetRef("WebServerConnectionInterface", connection);
		server.InitComponent();
	}

	/**
		The clients that the server serves.
	*/
	int GetConnectionCount() const
	{
		return server.GetConnectionCount();
	}

	bool IsListening() const
	{
		const imtcom::IServer* serverPtr = &server;

		return (port != 0) && (serverPtr->GetServerStatus() == imtcom::IServer::SS_LISTENING);
	}

	/**
		Send data to a subscription as a publisher does it.
	*/
	bool Publish(const imthttp::IRequest& subscriptionRequest, const QByteArray& data)
	{
		imthttp::ConstResponsePtr responsePtr(engine->CreateResponse(subscriptionRequest, imthttp::IProtocolEngine::SC_OK, data, QByteArrayLiteral("application/json")).PopInterfacePtr());
		const imthttp::IResponseDispatcher* dispatcherPtr = &server;

		return dispatcherPtr->SendResponse(subscriptionRequest.GetRequestId(), responsePtr);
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
	The server with the manager of the workers, connected as in the composition WebSocketServerFramework.
*/
struct SQueryServer
{
	explicit SQueryServer(int workerLimit = 4)
		:port(FindFreePort())
	{
		CQueryServletComp::s_startedCount = 0;
		CQueryServletComp::s_finishedCount = 0;

		engine->InitComponent();
		httpEngine->InitComponent();
		servlet->InitComponent();
		connection->SetIntAttr("DefaultWebSocketPort", port);
		connection->InitComponent();

		server->SetBoolAttr("StartServerOnCreate", true);
		server->SetRef("ProtocolEngine", engine);
		server->SetRef("HttpProtocolEngine", httpEngine);
		server->SetRef("RequestServerHandler", servlet);
		server->SetRef("WebServerConnectionInterface", connection);
		server->InitComponent();

		manager.SetFactory("RequestHandler", &workerServletFactory);
		manager.SetRef("RequestManager", server);
		manager.SetIntAttr("ThreadsLimit", workerLimit);
		manager.InitComponent();
		servlet->workerManagerPtr = &manager;
	}

	~SQueryServer()
	{
		servlet->workerManagerPtr = nullptr;

		// The workers end as at the end of the application
		QMetaObject::invokeMethod(&manager, "AboutToQuit", Qt::DirectConnection);
	}

	int port = 0;
	Engine engine;
	icomp::TSimSharedComponentPtr<imthttp::CHttpProtocolEngineComp> httpEngine;
	icomp::TSimSharedComponentPtr<CWorkerServletComp> servlet;
	Connection connection;
	icomp::TSimSharedComponentPtr<imthttp::CWebSocketServerComp> server;
	icomp::TSimComponentsFactory<CQueryServletComp> workerServletFactory;
	icomp::TSimComponentWrap<imthttp::CWorkerManagerComp> manager;
};


QString MakeQuery(const QString& id, const QString& text)
{
	const QJsonObject query{
		{QStringLiteral("type"), QStringLiteral("query")},
		{QStringLiteral("id"), id},
		{QStringLiteral("payload"), QJsonObject{{QStringLiteral("data"), text}}}};

	return QString::fromUtf8(QJsonDocument(query).toJson(QJsonDocument::Compact));
}


/**
	A client that keeps the answers to its queries.
*/
struct SQueryClient
{
	explicit SQueryClient(int port)
	{
		QObject::connect(&socket, &QWebSocket::textMessageReceived, &socket, [this](const QString& message){
			const QJsonObject object = QJsonDocument::fromJson(message.toUtf8()).object();
			if (object.value("type").toString() == QStringLiteral("query_data")){
				answers[object.value("id").toString()] << object.value("payload").toObject().value("text").toString();
			}
		});
		socket.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(port)));
	}

	QHash<QString, QStringList> answers;
	QWebSocket socket;
};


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


// A client connected before the port changes stays connected and is served: when it disconnects the server forgets it as
// usual
void CWebSocketServerPortTest::PortChangeKeepsConnectionsTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), 1, 5000);

	const int newPort = FindFreePort();
	QVERIFY(newPort != 0 && newPort != server.port);
	server.connection->SetPort(imtcom::IServerConnectionInterface::PT_WEBSOCKET, newPort);
	QVERIFY(IsAccepted(newPort));

	QTest::qWait(300);
	QCOMPARE(client.state(), QAbstractSocket::ConnectedState);
	QCOMPARE(server.GetConnectionCount(), 1);

	client.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), 0, 5000);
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
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), 1, 5000);

	client.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), 0, 5000);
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
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), 0, 5000);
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
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), 1, 5000);

	server.server.SetComponentContext(icomp::IComponentContextSharedPtr(), nullptr, false);

	QCOMPARE(server.GetConnectionCount(), 0);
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
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), 1, 5000);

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
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), 0, 5000);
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


// A connected client has no thread of its own: 200 clients are served by 3 threads, all their messages are processed
void CWebSocketServerPortTest::ManyClientsAreServedByFewThreadsTest()
{
	SServer server(true, 0, false, false, 3);
	server.servlet->processingTimeMs = 2;
	QVERIFY(server.IsListening());

	const int clientCount = 200;
	std::vector<std::unique_ptr<QWebSocket>> clients;
	for (int index = 0; index < clientCount; ++index){
		clients.push_back(std::make_unique<QWebSocket>());
		clients.back()->open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.GetConnectionCount(), clientCount, 20000);
	QTRY_VERIFY_WITH_TIMEOUT(std::all_of(clients.cbegin(), clients.cend(), [](const std::unique_ptr<QWebSocket>& clientPtr){
		return clientPtr->state() == QAbstractSocket::ConnectedState;
	}), 20000);

	for (const std::unique_ptr<QWebSocket>& clientPtr : clients){
		clientPtr->sendTextMessage(QStringLiteral(R"({"type": "start", "id": "subscription"})"));
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetRequestCount(), clientCount, 20000);

	QVERIFY2(server.servlet->maxRunningCount <= 3, qPrintable(QString::number(server.servlet->maxRunningCount)));
	QVERIFY(server.servlet->threadIds.size() <= 3);
	QVERIFY(!server.servlet->threadIds.contains(QThread::currentThreadId()));
}


void CWebSocketServerPortTest::MessagesOfAClientKeepTheirOrderTest()
{
	SServer server(true, 0, false, false, 8);
	QVERIFY(server.IsListening());

	const int clientCount = 5;
	const int messageCount = 100;
	std::vector<std::unique_ptr<QWebSocket>> clients;
	for (int index = 0; index < clientCount; ++index){
		clients.push_back(std::make_unique<QWebSocket>());
		clients.back()->open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
		QTRY_COMPARE_WITH_TIMEOUT(clients.back()->state(), QAbstractSocket::ConnectedState, 5000);
	}

	QByteArrayList expectedIds;
	for (int message = 0; message < messageCount; ++message){
		expectedIds << QByteArray::number(message);
		for (const std::unique_ptr<QWebSocket>& clientPtr : clients){
			clientPtr->sendTextMessage(QStringLiteral(R"({"type": "stop", "id": "%1"})").arg(message));
		}
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetRequestCount(), clientCount * messageCount, 20000);

	QCOMPARE(server.servlet->requestIds.size(), clientCount);
	for (const QByteArrayList& ids : std::as_const(server.servlet->requestIds)){
		QCOMPARE(ids, expectedIds);
	}
}


// The text of the type of an answer in the data of a request does not make the request an answer: it does not go behind the next ones
void CWebSocketServerPortTest::MessageWithTheTextOfAnAnswerKeepsItsOrderTest()
{
	SServer server(true, 0, false, false, 8);
	server.servlet->processingTimeMs = 1;
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);

	const int messageCount = 100;
	QByteArrayList expectedIds;
	for (int message = 0; message < messageCount; ++message){
		expectedIds << QByteArray::number(message);
		const QString variable = (message % 2 == 0) ? QStringLiteral("query_data") : QStringLiteral("other");
		client.sendTextMessage(QStringLiteral(R"({"payload": {"type": "%1"}, "type": "stop", "id": "%2"})").arg(variable).arg(message));
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetRequestCount(), messageCount, 20000);

	QCOMPARE(server.servlet->requestIds.size(), 1);
	QCOMPARE(*server.servlet->requestIds.cbegin(), expectedIds);
}


void CWebSocketServerPortTest::AnswerIsFoundByItsTypeTest_data()
{
	QTest::addColumn<QString>("message");
	QTest::addColumn<bool>("isAnswer");

	QTest::newRow("answer") << R"({"type":"query_data","id":"1","payload":{}})" << true;
	QTest::newRow("spaces") << "{ \"type\" \n:\t\"query_data\" }" << true;
	QTest::newRow("type-is-last") << R"({"id":"1","payload":{"type":"data","list":[{"a":"}\"{"}]},"type":"query_data"})" << true;
	QTest::newRow("value-named-type") << R"({"id":"type","type":"query_data"})" << true;
	QTest::newRow("variable") << R"({"type":"query","id":"1","payload":{"data":"query_data"}})" << false;
	QTest::newRow("nested-type") << R"({"payload":{"type":"query_data"},"type":"query"})" << false;
	QTest::newRow("type-in-a-string") << R"({"payload":"{\"type\":\"query_data\"}","type":"query"})" << false;
	QTest::newRow("longer-type") << R"({"type":"query_data_2"})" << false;
	QTest::newRow("id") << R"({"id":"query_data","type":"start"})" << false;
	QTest::newRow("not-finished") << R"({"type)" << false;
	QTest::newRow("without-value") << R"({"type")" << false;
	QTest::newRow("escape-at-the-end") << R"({"a\)" << false;
	QTest::newRow("empty") << "" << false;
}


void CWebSocketServerPortTest::AnswerIsFoundByItsTypeTest()
{
	QFETCH(QString, message);
	QFETCH(bool, isAnswer);

	QCOMPARE(imthttp::CWebSocketServerComp::IsAnswerMessage(message), isAnswer);
}


void CWebSocketServerPortTest::ClientsWithEqualSubscriptionIdsGetTheirOwnDataTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QWebSocket clients[2];
	QStringList received[2];
	for (int index = 0; index < 2; ++index){
		connect(&clients[index], &QWebSocket::textMessageReceived, &clients[index], [&received, index](const QString& message){
			if (message.contains(QStringLiteral("secret"))){
				received[index] << message;
			}
		});
		clients[index].open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
		QTRY_COMPARE_WITH_TIMEOUT(clients[index].state(), QAbstractSocket::ConnectedState, 5000);
		clients[index].sendTextMessage(QStringLiteral(R"({"type": "start", "id": "same", "payload": "client%1"})").arg(index));
		QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), index + 1, 5000);
	}

	QVERIFY(server.Publish(*server.servlet->subscriptionRequests.value("client0"), "secret0"));
	QVERIFY(server.Publish(*server.servlet->subscriptionRequests.value("client1"), "secret1"));
	QTRY_VERIFY_WITH_TIMEOUT(!received[0].isEmpty() && !received[1].isEmpty(), 5000);
	QTest::qWait(100);

	for (int index = 0; index < 2; ++index){
		QCOMPARE(received[index].size(), 1);
		QVERIFY(received[index].first().contains(QStringLiteral("secret%1").arg(index)));
	}

	// The end of the subscription of one client leaves the other one its data
	clients[1].sendTextMessage(QStringLiteral(R"({"type": "stop", "id": "same"})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->releasedCount.load(), 1, 5000);
	QVERIFY(server.Publish(*server.servlet->subscriptionRequests.value("client0"), "secret2"));
	QTRY_COMPARE_WITH_TIMEOUT(received[0].size(), 2, 5000);
	QCOMPARE(received[1].size(), 1);
}


// The requests of the server go to a client by the ID that it has told: a subscription of another client with this ID does not get them
void CWebSocketServerPortTest::SubscriptionIdDoesNotTakeTheIdOfAnotherClientTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QWebSocket agent;
	QWebSocket client;
	QStringList agentReceived;
	QStringList clientReceived;
	connect(&agent, &QWebSocket::textMessageReceived, &agent, [&agentReceived](const QString& message){ agentReceived << message; });
	connect(&client, &QWebSocket::textMessageReceived, &client, [&clientReceived](const QString& message){ clientReceived << message; });
	for (QWebSocket* socketPtr : {&agent, &client}){
		socketPtr->open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
		QTRY_COMPARE_WITH_TIMEOUT(socketPtr->state(), QAbstractSocket::ConnectedState, 5000);
	}

	agent.sendTextMessage(QStringLiteral(R"({"type": "connection_init", "clientid": "agent"})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetRequestCount(), 1, 5000);
	client.sendTextMessage(QStringLiteral(R"({"type": "start", "id": "agent"})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 1, 5000);

	std::unique_ptr<imthttp::CWebSocketRequest> requestPtr = std::make_unique<imthttp::CWebSocketRequest>(*server.engine);
	requestPtr->SetBody("secret");
	imthttp::ConstRequestPtr serverRequestPtr(requestPtr.release());
	const imthttp::IResponseDispatcher* dispatcherPtr = &server.server;
	QVERIFY(dispatcherPtr->SendRequest("agent", serverRequestPtr));

	QTRY_VERIFY_WITH_TIMEOUT(agentReceived.contains(QStringLiteral("secret")), 5000);
	QVERIFY(!clientReceived.contains(QStringLiteral("secret")));
}


// The only thread waits for the answer of the client, and a request of the client is in front of it: the answer comes nevertheless
void CWebSocketServerPortTest::AnswerDoesNotWaitForTheRequestsTest()
{
	SServer server(true, 0, false, false, 1);
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);

	client.sendTextMessage(QStringLiteral(R"({"type": "stop", "id": "waiting"})"));
	client.sendTextMessage(QStringLiteral(R"({"type": "stop", "id": "next"})"));
	client.sendTextMessage(QStringLiteral(R"({"type": "query_data", "id": "answer", "payload": {}})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetRequestCount(), 3, 10000);

	QVERIFY(server.servlet->isAnswered);
}


// The request of a subscription is not kept until the client disconnects: a client that stays connected can subscribe again and again
void CWebSocketServerPortTest::StoppedSubscriptionIsReleasedTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);

	client.sendTextMessage(QStringLiteral(R"({"type": "start", "id": "first"})"));
	client.sendTextMessage(QStringLiteral(R"({"type": "start", "id": "second"})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 2, 5000);

	client.sendTextMessage(QStringLiteral(R"({"type": "stop", "id": "first"})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->releasedCount.load(), 1, 5000);
	QTest::qWait(100);
	QCOMPARE(server.servlet->releasedCount.load(), 1);
	QCOMPARE(client.state(), QAbstractSocket::ConnectedState);
}


// The response of a worker comes after the message was processed: every client gets the answers to its own queries, also when the
// clients give them the same IDs
void CWebSocketServerPortTest::QueriesAreAnsweredByWorkersTest()
{
	SQueryServer server;
	SQueryClient first(server.port);
	SQueryClient second(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(first.socket.state(), QAbstractSocket::ConnectedState, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(second.socket.state(), QAbstractSocket::ConnectedState, 5000);

	constexpr int queryCount = 20;
	for (int index = 0; index < queryCount; ++index){
		first.socket.sendTextMessage(MakeQuery(QString::number(index), QStringLiteral("first%1").arg(index)));
		second.socket.sendTextMessage(MakeQuery(QString::number(index), QStringLiteral("second%1").arg(index)));
	}

	QTRY_COMPARE_WITH_TIMEOUT(first.answers.size(), queryCount, 10000);
	QTRY_COMPARE_WITH_TIMEOUT(second.answers.size(), queryCount, 10000);
	QTest::qWait(100);

	for (int index = 0; index < queryCount; ++index){
		QCOMPARE(first.answers.value(QString::number(index)), QStringList(QStringLiteral("first%1").arg(index)));
		QCOMPARE(second.answers.value(QString::number(index)), QStringList(QStringLiteral("second%1").arg(index)));
	}
}


void CWebSocketServerPortTest::AnswerKeepsTheIdOfTheQueryTest_data()
{
	QTest::addColumn<QString>("id");

	QTest::newRow("quote") << QStringLiteral("a\"b");
	QTest::newRow("backslash") << QStringLiteral("a\\b");
	QTest::newRow("line-feed") << QStringLiteral("a\nb");
	QTest::newRow("not-latin") << QString::fromUtf8("\xD0\xB8\xD0\xB4");
	QTest::newRow("json") << QStringLiteral(R"(1","payload":{"text":"other"},"x":")");
}


// The ID is any text of the client: the answer is a correct JSON and has the same ID
void CWebSocketServerPortTest::AnswerKeepsTheIdOfTheQueryTest()
{
	QFETCH(QString, id);

	SQueryServer server;
	SQueryClient client(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::ConnectedState, 5000);

	client.socket.sendTextMessage(MakeQuery(id, QStringLiteral("answer")));

	QTRY_COMPARE_WITH_TIMEOUT(client.answers.value(id), QStringList(QStringLiteral("answer")), 3000);
	QCOMPARE(client.answers.size(), 1);
}


// The client does not wait for its timeout when the servlet has failed
void CWebSocketServerPortTest::FailedQueryIsAnsweredTest()
{
	SQueryServer server;
	SQueryClient client(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::ConnectedState, 5000);

	client.socket.sendTextMessage(MakeQuery(QStringLiteral("failed"), QStringLiteral("fail")));

	QTRY_COMPARE_WITH_TIMEOUT(client.answers.value(QStringLiteral("failed")).size(), 1, 5000);
}


// The client disconnects while a worker processes its query: the response is dropped, the others are served
void CWebSocketServerPortTest::QueryOfAGoneClientIsDroppedTest()
{
	SQueryServer server;
	SQueryClient gone(server.port);
	SQueryClient other(server.port);
	QTRY_COMPARE_WITH_TIMEOUT(gone.socket.state(), QAbstractSocket::ConnectedState, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(other.socket.state(), QAbstractSocket::ConnectedState, 5000);

	gone.socket.sendTextMessage(MakeQuery(QStringLiteral("same"), QStringLiteral("slow")));
	QTRY_COMPARE_WITH_TIMEOUT(CQueryServletComp::s_startedCount.load(), 1, 5000);
	gone.socket.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.server->GetConnectionCount(), 1, 5000);

	other.socket.sendTextMessage(MakeQuery(QStringLiteral("same"), QStringLiteral("other")));
	QTRY_COMPARE_WITH_TIMEOUT(CQueryServletComp::s_finishedCount.load(), 2, 5000);
	QTRY_VERIFY_WITH_TIMEOUT(!other.answers.isEmpty(), 5000);
	QTest::qWait(100);

	QCOMPARE(other.answers.value(QStringLiteral("same")), QStringList(QStringLiteral("other")));
}


void CWebSocketServerPortTest::SubscriptionsAreReleasedWhenClientDisconnectsTest()
{
	SServer server;
	QVERIFY(server.IsListening());

	QWebSocket client;
	client.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	QTRY_COMPARE_WITH_TIMEOUT(client.state(), QAbstractSocket::ConnectedState, 5000);

	client.sendTextMessage(QStringLiteral(R"({"type": "start", "id": "first"})"));
	client.sendTextMessage(QStringLiteral(R"({"type": "start", "id": "second"})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->subscriptionCount.load(), 2, 5000);

	client.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->releasedCount.load(), 2, 5000);
	QCOMPARE(server.GetConnectionCount(), 0);
}


I_ADD_TEST(CWebSocketServerPortTest);


