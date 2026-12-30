// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CWebSocketServerSubscriptionTest.h"
#include "TSimModelComponentPtr.h"


// STL includes
#include <algorithm>
#include <memory>
#include <vector>

// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMutex>
#include <QtNetwork/QTcpServer>
#include <QtWebSockets/QWebSocket>

// ACF includes
#include <icomp/TSimComponentWrap.h>

// ImtCore includes
#include <imtcom/CServerConnectionInterfaceParamComp.h>
#include <imthttp/CWebSocketProtocolEngineComp.h>
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/CWebSocketServerComp.h>
#include <imthttp/IRequestServlet.h>


namespace
{


/**
	Servlet that remembers the subscriptions as the publishers do, until their requests are destroyed. It is called in the threads of the
	connections.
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

	// reimplemented (imthttp::IRequestServlet)
	bool IsCommandSupported(const QByteArray& /*commandId*/) const override
	{
		return true;
	}

	imthttp::ConstResponsePtr ProcessRequest(const imthttp::IRequest& request, const QByteArray& /*subCommandId*/) const override
	{
		auto* requestPtr = const_cast<imthttp::CWebSocketRequest*>(dynamic_cast<const imthttp::CWebSocketRequest*>(&request));
		if (requestPtr == nullptr){
			return {};
		}

		QMutexLocker locker(&m_mutex);

		switch (requestPtr->GetMethodType()){
		case imthttp::CWebSocketRequest::MT_CONNECTION_INIT:
			m_clientIds.append(requestPtr->GetClientId());
			break;
		case imthttp::CWebSocketRequest::MT_START:
		case imthttp::CWebSocketRequest::MT_SUBSCRIBE:
			requestPtr->RegisterRequestEventHandler(const_cast<CSubscriptionServletComp*>(this));
			m_subscriptions.append(requestPtr);
			break;
		default:
			break;
		}

		return {};
	}

	// reimplemented (imthttp::IRequestEventHandler)
	void OnRequestDestroyed(imthttp::IRequest* requestPtr) override
	{
		QMutexLocker locker(&m_mutex);

		m_subscriptions.removeIf([requestPtr](const imthttp::CWebSocketRequest* subscriptionPtr){
			return static_cast<const imthttp::IRequest*>(subscriptionPtr) == requestPtr;
		});
	}

	int GetSubscriptionCount() const
	{
		QMutexLocker locker(&m_mutex);

		return int(m_subscriptions.size());
	}

	QByteArray GetRequestId(int index) const
	{
		QMutexLocker locker(&m_mutex);

		return index < m_subscriptions.size() ? m_subscriptions[index]->GetRequestId() : QByteArray();
	}

	bool IsClientKnown(const QByteArray& clientId) const
	{
		QMutexLocker locker(&m_mutex);

		return m_clientIds.contains(clientId);
	}

	/** Send data to the subscription with the given index as the publishers do. */
	bool Publish(const imthttp::IResponseDispatcher& dispatcher, int index, const QByteArray& data) const
	{
		QMutexLocker locker(&m_mutex);

		if (index >= m_subscriptions.size()){
			return false;
		}

		const imthttp::CWebSocketRequest& request = *m_subscriptions[index];
		const QByteArray body = "{\"type\":\"next\",\"id\":\"" + request.GetQueryId() + "\",\"payload\":\"" + data + "\"}";
		imthttp::ConstResponsePtr responsePtr(request.GetProtocolEngine().CreateResponse(
					request, imthttp::IProtocolEngine::SC_OK, body, QByteArray()).PopInterfacePtr());

		return dispatcher.SendResponse(request.GetRequestId(), responsePtr);
	}

private:
	mutable QMutex m_mutex;
	mutable QList<const imthttp::CWebSocketRequest*> m_subscriptions;
	mutable QByteArrayList m_clientIds;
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
		servlet->InitComponent();
		connection->SetIntAttr("DefaultWebSocketPort", port);
		connection->InitComponent();

		server.SetBoolAttr("StartServerOnCreate", true);
		server.SetIdAttr("ProductId", "Test");
		server.SetRef("ProtocolEngine", engine);
		server.SetRef("RequestServerHandler", servlet);
		server.SetRef("WebServerConnectionInterface", connection);
		server.InitComponent();
	}

	bool Publish(int index, const QByteArray& data)
	{
		return servlet->Publish(server, index, data);
	}

	/** Check if the server keeps a route by the ID. A message is sent by it, if there is one. */
	bool HasRoute(const QByteArray& senderId)
	{
		return SendToClient(senderId, "route");
	}

	/** Send a request to the client, as the subscription manager of the server does. */
	bool SendToClient(const QByteArray& clientId, const QByteArray& data)
	{
		imthttp::ConstRequestPtr requestPtr(engine->CreateRequestForSend(
					*servlet, 0, "{\"type\":\"query\",\"id\":\"q\",\"payload\":\"" + data + "\"}", QByteArray()).PopInterfacePtr());

		return server.SendRequest(clientId, requestPtr);
	}

	int port = 0;
	icomp::TSimSharedComponentPtr<imthttp::CWebSocketProtocolEngineComp> engine;
	icomp::TSimSharedComponentPtr<CSubscriptionServletComp> servlet;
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
				payloads.append(QJsonDocument::fromJson(message.toUtf8()).object().value(QStringLiteral("payload")).toString());
			}
		});
		socket.open(QUrl(QStringLiteral("ws://127.0.0.1:%1").arg(server.port)));
	}

	bool IsConnected() const
	{
		return socket.state() == QAbstractSocket::ConnectedState;
	}

	void Init(const QString& clientId)
	{
		socket.sendTextMessage(QStringLiteral(R"({"type":"connection_init","clientid":"%1"})").arg(clientId));
	}

	void Subscribe(const QString& subscriptionId, const QString& type = QStringLiteral("start"))
	{
		socket.sendTextMessage(QStringLiteral(R"({"type":"%1","id":"%2"})").arg(type, subscriptionId));
	}

	void Stop(const QString& subscriptionId, const QString& type = QStringLiteral("stop"))
	{
		socket.sendTextMessage(QStringLiteral(R"({"type":"%1","id":"%2"})").arg(type, subscriptionId));
	}

	QWebSocket socket;
	QStringList payloads;
};


} // namespace


// The ID of the request is a route on the server, the ID of the client is kept as the ID of the query
void CWebSocketServerSubscriptionTest::RequestIdIsNotChosenByClientTest()
{
	icomp::TSimComponentWrap<imthttp::CWebSocketProtocolEngineComp> engine;
	engine.InitComponent();

	imthttp::CWebSocketRequest first(engine);
	imthttp::CWebSocketRequest second(engine);
	const QByteArray firstRequestId = first.GetRequestId();
	first.SetBody(R"({"type":"start","id":"same"})");
	second.SetBody(R"({"type":"start","id":"same"})");

	QCOMPARE(first.GetQueryId(), QByteArray("same"));
	QCOMPARE(second.GetQueryId(), QByteArray("same"));
	QVERIFY(!firstRequestId.isEmpty());
	QCOMPARE(first.GetRequestId(), firstRequestId);
	QVERIFY(first.GetRequestId() != second.GetRequestId());
}


void CWebSocketServerSubscriptionTest::SameSubscriptionIdOfTwoClientsTest_data()
{
	QTest::addColumn<QString>("type");

	QTest::newRow("start") << "start";
	QTest::newRow("subscribe") << "subscribe";
}


// Each of two clients with the same ID of the subscription gets its own data only
void CWebSocketServerSubscriptionTest::SameSubscriptionIdOfTwoClientsTest()
{
	QFETCH(QString, type);

	SServer server;
	SClient first(server);
	SClient second(server);
	QTRY_VERIFY_WITH_TIMEOUT(first.IsConnected() && second.IsConnected(), 5000);

	first.Subscribe("same", type);
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 1, 5000);
	second.Subscribe("same", type);
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 2, 5000);

	QVERIFY(server.Publish(0, "for first"));
	QVERIFY(server.Publish(1, "for second"));
	QTRY_COMPARE_WITH_TIMEOUT(first.payloads.size() + second.payloads.size(), 2, 5000);

	QCOMPARE(first.payloads, QStringList{"for first"});
	QCOMPARE(second.payloads, QStringList{"for second"});
}


// A subscription with the ID of another client does not take the requests of the server to that client
void CWebSocketServerSubscriptionTest::SubscriptionIdOfAnotherClientIdTest()
{
	SServer server;
	SClient client(server);
	SClient other(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected() && other.IsConnected(), 5000);

	client.Init("client");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->IsClientKnown("client"), 5000);
	other.Subscribe("client");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 1, 5000);

	QVERIFY(server.SendToClient("client", "request"));
	QVERIFY(server.Publish(0, "data"));
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads.size() + other.payloads.size(), 2, 5000);

	QCOMPARE(client.payloads, QStringList{"request"});
	QCOMPARE(other.payloads, QStringList{"data"});
}


// The other way round: a client named as a subscription does not take its data
void CWebSocketServerSubscriptionTest::ClientIdOfAnotherSubscriptionIdTest()
{
	SServer server;
	SClient client(server);
	SClient other(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected() && other.IsConnected(), 5000);

	client.Subscribe("subscription");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 1, 5000);
	other.Init("subscription");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->IsClientKnown("subscription"), 5000);

	QVERIFY(server.Publish(0, "data"));
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads.size() + other.payloads.size(), 1, 5000);
	QCOMPARE(client.payloads, QStringList{"data"});
}


// The client that is gone does not take the route of another one with the same ID of the subscription
void CWebSocketServerSubscriptionTest::DisconnectedClientTest()
{
	SServer server;
	SClient first(server);
	SClient second(server);
	QTRY_VERIFY_WITH_TIMEOUT(first.IsConnected() && second.IsConnected(), 5000);

	first.Subscribe("same");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 1, 5000);
	second.Subscribe("same");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 2, 5000);

	second.socket.close();
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 1, 5000);
	QTRY_COMPARE_WITH_TIMEOUT(second.socket.state(), QAbstractSocket::UnconnectedState, 5000);
	// The server has handled the disconnection too: its slot is queued in this thread
	QTest::qWait(100);

	QVERIFY(server.Publish(0, "data"));
	QTRY_COMPARE_WITH_TIMEOUT(first.payloads, QStringList{"data"}, 5000);
}


void CWebSocketServerSubscriptionTest::StoppedSubscriptionIsReleasedTest_data()
{
	QTest::addColumn<QString>("startType");
	QTest::addColumn<QString>("stopType");

	QTest::newRow("stop") << "start" << "stop";
	QTest::newRow("complete") << "subscribe" << "complete";
}


// The stopped subscription is not kept until the client is gone. The other subscriptions stay, also the one of another client with its ID
void CWebSocketServerSubscriptionTest::StoppedSubscriptionIsReleasedTest()
{
	QFETCH(QString, startType);
	QFETCH(QString, stopType);

	SServer server;
	SClient client(server);
	SClient other(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected() && other.IsConnected(), 5000);

	client.Init("client");
	client.Subscribe("same", startType);
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 1, 5000);
	client.Subscribe("second", startType);
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 2, 5000);
	other.Subscribe("same", startType);
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 3, 5000);

	const QByteArray stoppedRequestId = server.servlet->GetRequestId(0);
	QVERIFY(server.HasRoute(stoppedRequestId));
	client.Stop("same", stopType);
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 2, 5000);
	QTRY_VERIFY_WITH_TIMEOUT(!server.HasRoute(stoppedRequestId), 5000);

	QTRY_VERIFY_WITH_TIMEOUT(client.payloads.contains("route"), 5000);
	client.payloads.clear();
	QVERIFY(server.Publish(0, "for second"));
	QVERIFY(server.Publish(1, "for other"));
	QVERIFY(server.SendToClient("client", "request"));
	QTRY_VERIFY_WITH_TIMEOUT(client.payloads.contains("request") && !other.payloads.isEmpty(), 5000);
	QVERIFY(client.payloads.contains("for second"));
	QVERIFY(!client.payloads.contains("for other"));
	QCOMPARE(other.payloads, QStringList{"for other"});
}


void CWebSocketServerSubscriptionTest::SubscribeAgainWithSameIdTest()
{
	SServer server;
	SClient client(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), 5000);

	client.Subscribe("same");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 1, 5000);
	const QByteArray firstRequestId = server.servlet->GetRequestId(0);

	client.Stop("same");
	client.Subscribe("same");
	QTRY_VERIFY_WITH_TIMEOUT(server.servlet->GetSubscriptionCount() == 1 && server.servlet->GetRequestId(0) != firstRequestId, 5000);

	QVERIFY(!server.HasRoute(firstRequestId));
	QVERIFY(server.Publish(0, "data"));
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads, QStringList{"data"}, 5000);
}


// The threads of the connections still have messages to process when the server deletes the sockets
void CWebSocketServerSubscriptionTest::ClientsLeaveWhileMessagesAreProcessedTest()
{
	SServer server;

	for (int round = 0; round < 15; ++round){
		std::vector<std::unique_ptr<SClient>> clients;
		for (int index = 0; index < 8; ++index){
			clients.push_back(std::make_unique<SClient>(server));
		}
		QTRY_VERIFY_WITH_TIMEOUT(std::all_of(clients.begin(), clients.end(), [](const auto& clientPtr){ return clientPtr->IsConnected(); }), 5000);

		for (const auto& clientPtr : clients){
			for (int message = 0; message < 200; ++message){
				clientPtr->Subscribe(QString::number(message));
			}
			clientPtr->socket.flush();
		}
		QTRY_VERIFY_WITH_TIMEOUT(server.servlet->GetSubscriptionCount() > 0, 5000);

		for (const auto& clientPtr : clients){
			clientPtr->socket.abort();
		}
		QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 0, 5000);
	}

	// The threads are used again, the server serves the next client
	SClient client(server);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), 5000);
	client.Subscribe("last");
	QTRY_COMPARE_WITH_TIMEOUT(server.servlet->GetSubscriptionCount(), 1, 5000);
	QVERIFY(server.Publish(0, "data"));
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads, QStringList{"data"}, 5000);
}


I_ADD_TEST(CWebSocketServerSubscriptionTest);


