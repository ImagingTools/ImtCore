// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CBeastServerWebSocketTest.h"
#include "BeastTestServer.h"
#include "CompressingTestClient.h"
#include "WebSocketTestClient.h"


// STL includes
#include <algorithm>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

// Qt includes
#include <QtCore/QRandomGenerator>

// ACF includes
#include <imod/CSingleModelObserverBase.h>
#include <iprm/COptionsManager.h>

// ImtCore includes
#include <imtclientgql/CSubscriptionManagerComp.h>
#include <imtgql/CGqlContext.h>

// ImtCore includes
#include <imtbeast/CConnectionManager.h>


namespace
{


constexpr int s_timeoutMs = 10000;


QByteArray CreateHandshake(const QByteArray& headers = QByteArray())
{
	return "GET /Test/wssub HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\n"
				"Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n" + headers + "\r\n";
}


/** Send the data and read the head of the answer. */
QByteArray Exchange(QTcpSocket& socket, int port, const QByteArray& data)
{
	if (socket.state() != QAbstractSocket::ConnectedState){
		socket.connectToHost(QHostAddress::LocalHost, quint16(port));
		if (!socket.waitForConnected(s_timeoutMs)){
			return {};
		}
	}

	socket.write(data);

	QByteArray retVal;
	// With the event loop: the servlets are called in this thread
	(void)QTest::qWaitFor([&socket, &retVal](){
		retVal += socket.readAll();

		return retVal.contains("\r\n\r\n") || (socket.state() != QAbstractSocket::ConnectedState);
	}, s_timeoutMs);

	return retVal;
}


class CSubprotocolListComp: public icomp::CComponentBase, public iprm::COptionsManager
{
public:
	typedef icomp::CComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSubprotocolListComp);
		I_REGISTER_INTERFACE(iprm::IOptionsList);
	I_END_COMPONENT;
};


// Send synchronously while OpenWebSocket still occupies the strand. No queued write can run yet.
class CBurstManager: public imtbeast::CConnectionManager
{
public:
	using CConnectionManager::CConnectionManager;

	imtbeast::WebSocketSessionPtr OpenWebSocket(imtbeast::ConnectionId id, const imtbeast::WebSocketHandshake&) override
	{
		int retained = 0;
		for (int index = 0; index < 100; ++index){
			QByteArray message(512, char(index));
			GetNetwork().Send(id, message);
			if (!message.isDetached()){
				++retained;
			}
		}
		retainedCount = retained;

		return {};
	}

	std::atomic<int> retainedCount{-1};
};


/** Remembers the changes of the status of the clients. */
class CStatusObserver: public imod::CSingleModelObserverBase
{
public:
	QStringList GetChanges() const
	{
		QMutexLocker locker(&m_mutex);

		return m_changes;
	}

	int updateMs = 0;

protected:
	// reimplemented (imod::CSingleModelObserverBase)
	void OnUpdate(const istd::IChangeable::ChangeSet& changeSet) override
	{
		// Not the first update of an observer
		if (!changeSet.GetChangeInfo("ClientId").isValid()){
			return;
		}

		QThread::msleep(updateMs);

		QMutexLocker locker(&m_mutex);

		typedef imtcom::IConnectionStatusProvider Status;
		const bool isLogin = changeSet.Contains(Status::CF_CONNECTED);
		const bool isLogout = changeSet.Contains(Status::CF_DISCONNECTED);
		const QString expected = isLogin ? QStringLiteral("Login") : QStringLiteral("Logout");
		// CAgentChangeObserverComp of Agentino looks for the status
		const bool hasStatus = changeSet.Contains(Status::CS_CONNECTED);
		if ((isLogin == isLogout) || (hasStatus != isLogin) || (changeSet.GetDescription() != expected)){
			m_changes.append(QStringLiteral("Invalid connection flags"));

			return;
		}

		m_changes.append(expected + QLatin1Char(' ') + changeSet.GetChangeInfo("ClientId").toString());
	}

private:
	mutable QMutex m_mutex;
	QStringList m_changes;
};


/** Hears nothing, only the registration of its subscription is tested. */
class CTestSubscriptionClient: virtual public imtclientgql::IGqlSubscriptionClient
{
public:
	void OnResponseReceived(const QByteArray& /*subscriptionId*/, const QByteArray& /*subscriptionData*/) override
	{
	}

	void OnSubscriptionStatusChanged(const QByteArray& /*subscriptionId*/, const SubscriptionStatus& /*status*/, const QString& /*message*/) override
	{
	}
};


} // namespace


void CBeastServerWebSocketTest::HttpAndWebSocketOnOnePortTest()
{
	BeastTestServer server;
	QVERIFY(server.IsListening());

	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);

	client.Init("client");
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads, QStringList{"ack"}, s_timeoutMs);
	client.Send("start", "1");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);

	QTcpSocket socket;
	QVERIFY(Exchange(socket, server.port, "GET /path HTTP/1.1\r\nHost: a\r\n\r\n").startsWith("HTTP/1.1 200"));

	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), "data"), 1);
	QVERIFY(server.SendToClient("client", "request"));
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads, QStringList({"ack", "data", "request"}), s_timeoutMs);
}


void CBeastServerWebSocketTest::SubprotocolTest()
{
	icomp::TSimSharedComponentPtr<CSubprotocolListComp> subprotocols;
	subprotocols->InitComponent();
	subprotocols->InsertOption("graphql-transport-ws", "graphql-transport-ws");

	BeastTestServer server([&subprotocols](BeastTestServer& self){ self.GetServer().SetRef("SupportedSubprotocols", subprotocols); });

	QTcpSocket known;
	const QByteArray knownAnswer = Exchange(known, server.port, CreateHandshake("Sec-WebSocket-Protocol: other, graphql-transport-ws\r\n"));
	QVERIFY2(knownAnswer.startsWith("HTTP/1.1 101"), knownAnswer.constData());
	QVERIFY2(knownAnswer.contains("Sec-WebSocket-Protocol: graphql-transport-ws\r\n"), knownAnswer.constData());

	QTcpSocket unknown;
	const QByteArray unknownAnswer = Exchange(unknown, server.port, CreateHandshake("Sec-WebSocket-Protocol: other\r\n"));
	QVERIFY(unknownAnswer.startsWith("HTTP/1.1 101"));
	QVERIFY(!unknownAnswer.contains("Sec-WebSocket-Protocol"));
}


void CBeastServerWebSocketTest::OriginTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.GetServer().InsertMultiAttr("AllowedOrigins", QByteArray("https://good.example")); });

	QTcpSocket good;
	QVERIFY(Exchange(good, server.port, CreateHandshake("Origin: https://good.example\r\n")).startsWith("HTTP/1.1 101"));

	QTcpSocket bad;
	QVERIFY(Exchange(bad, server.port, CreateHandshake("Origin: https://bad.example\r\n")).startsWith("HTTP/1.1 403"));

	// Not a browser
	QTcpSocket program;
	QVERIFY(Exchange(program, server.port, CreateHandshake()).startsWith("HTTP/1.1 101"));
}


void CBeastServerWebSocketTest::SameSubscriptionIdOfTwoClientsTest()
{
	BeastTestServer server;
	WebSocketTestClient first(server.port);
	WebSocketTestClient second(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(first.IsConnected() && second.IsConnected(), s_timeoutMs);

	first.Send("start", "same");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);
	second.Send("subscribe", "same");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 2, s_timeoutMs);

	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), "for first", 0), 1);
	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), "for second", 1), 1);
	QTRY_COMPARE_WITH_TIMEOUT(first.payloads.size() + second.payloads.size(), 2, s_timeoutMs);
	QCOMPARE(first.payloads, QStringList{"for first"});
	QCOMPARE(second.payloads, QStringList{"for second"});

	// The client that is gone does not take the subscription of the other one with it
	second.socket.abort();
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);
	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), "again"), 1);
	QTRY_COMPARE_WITH_TIMEOUT(first.payloads, QStringList({"for first", "again"}), s_timeoutMs);
}


void CBeastServerWebSocketTest::StoppedSubscriptionIsReleasedTest()
{
	BeastTestServer server;
	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);

	client.Send("start", "first");
	client.Send("start", "second");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 2, s_timeoutMs);
	const QByteArray stoppedRequestId = server.webSocketServlet->GetRequestId(0);
	QVERIFY(server.SendToClient(stoppedRequestId, "route"));

	client.Send("stop", "first");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);
	QTRY_VERIFY_WITH_TIMEOUT(!server.SendToClient(stoppedRequestId, "no route"), s_timeoutMs);

	client.payloads.clear();
	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), "data"), 1);
	QTRY_VERIFY_WITH_TIMEOUT(client.payloads.contains("data"), s_timeoutMs);
}


void CBeastServerWebSocketTest::QueryIsAnsweredOnceTest()
{
	BeastTestServer server;
	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);

	client.socket.sendTextMessage(R"({"type":"query","id":"7","payload":{"data":"text"}})");
	QTRY_COMPARE_WITH_TIMEOUT(client.messages.size(), 1, s_timeoutMs);

	const QJsonObject answer = QJsonDocument::fromJson(client.messages.first().toUtf8()).object();
	QCOMPARE(answer.value("type").toString(), QString("query_data"));
	QCOMPARE(answer.value("id").toString(), QString("7"));
	QCOMPARE(answer.value("payload").toObject().value("data").toString(), QString("text"));
}


void CBeastServerWebSocketTest::FailedQueryIsAnsweredTest()
{
	BeastTestServer server;
	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);

	client.socket.sendTextMessage(R"({"type":"query","id":"7","payload":{"data":"throw"}})");
	QTRY_COMPARE_WITH_TIMEOUT(client.messages.size(), 1, s_timeoutMs);

	const QJsonObject answer = QJsonDocument::fromJson(client.messages.first().toUtf8()).object();
	QCOMPARE(answer.value("type").toString(), QString("query_data"));
	QCOMPARE(answer.value("id").toString(), QString("7"));
	QCOMPARE(answer.value("status").toInt(), 500);
	QVERIFY(server.webSocketServlet->failedQuery.isNull());
	QVERIFY(answer.value("payload").toObject().contains("errors"));
}


// A proxy adds its address in a field of its own: with the first field alone the client could choose its address
void CBeastServerWebSocketTest::ForwardedForTest()
{
	BeastTestServer server;
	QTcpSocket socket;
	QVERIFY(Exchange(socket, server.port, CreateHandshake("X-Forwarded-For: 1.1.1.1\r\nx-forwarded-for: 2.2.2.2, 3.3.3.3\r\n")).startsWith("HTTP/1.1 101"));

	const QByteArray query = R"({"type":"query","id":"1","headers":{"x-forwarded-for":"4.4.4.4"},"payload":{"data":"a"}})";
	QVERIFY(query.size() < 126);
	socket.write(QByteArray::fromHex("81") + char(0x80 | query.size()) + QByteArray(4, '\0') + query);
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetForwardedFor(), QByteArray("1.1.1.1, 2.2.2.2, 3.3.3.3"), s_timeoutMs);
}


// The messages of a client are processed one at a time by many threads. More of them than the server keeps waiting: it stops reading meanwhile
void CBeastServerWebSocketTest::MessagesKeepTheirOrderTest()
{
	BeastTestServer server;
	std::vector<std::unique_ptr<WebSocketTestClient>> clients;
	for (int index = 0; index < 8; ++index){
		clients.push_back(std::make_unique<WebSocketTestClient>(server.port));
	}
	QTRY_VERIFY_WITH_TIMEOUT(std::all_of(clients.begin(), clients.end(), [](const auto& clientPtr){ return clientPtr->IsConnected(); }), s_timeoutMs);

	constexpr int messageCount = 500;
	for (int message = 0; message < messageCount; ++message){
		for (std::size_t index = 0; index < clients.size(); ++index){
			clients[index]->Send("start", QStringLiteral("%1/%2").arg(index).arg(message));
		}
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetMessages().size(), qsizetype(messageCount * clients.size()), 30000);
	QVERIFY(server.webSocketServlet->GetThreadCount() > 1);

	QMap<QByteArray, int> nextMessages;
	const QByteArrayList messages = server.webSocketServlet->GetMessages();
	for (const QByteArray& message : messages){
		const QByteArrayList parts = message.split('/');
		QCOMPARE(parts[1].toInt(), nextMessages[parts[0]]++);
	}
}


void CBeastServerWebSocketTest::FailedServletKeepsConnectionTest()
{
	BeastTestServer server;
	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);

	client.Send("start", "throw");
	client.Send("start", "next");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);
	QVERIFY(client.IsConnected());
}


void CBeastServerWebSocketTest::TooBigMessageClosesConnectionTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetIntAttr("MaxMessageSize", 100000); });
	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);

	client.Send("start", QString(90000, QLatin1Char('a')));
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);

	client.Send("start", QString(110000, QLatin1Char('b')));
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::UnconnectedState, s_timeoutMs);
	QCOMPARE(client.socket.closeCode(), QWebSocketProtocol::CloseCodeTooMuchData);
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 0, s_timeoutMs);
}


void CBeastServerWebSocketTest::CompressionTest_data()
{
	QTest::addColumn<bool>("isWindowLimitOffered");
	QTest::addColumn<QByteArray>("extension");

	QTest::newRow("Chrome") << true << QByteArray("permessage-deflate; server_no_context_takeover; client_no_context_takeover; server_max_window_bits=11; client_max_window_bits=11");
	// It must get no limit of its window that it has not offered
	QTest::newRow("Firefox") << false << QByteArray("permessage-deflate; server_no_context_takeover; client_no_context_takeover; server_max_window_bits=11");
}


void CBeastServerWebSocketTest::CompressionTest()
{
	QFETCH(bool, isWindowLimitOffered);
	QFETCH(QByteArray, extension);

	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetBoolAttr("WebSocketCompression", true); });
	CompressingTestClient client(server.port, isWindowLimitOffered);
	QVERIFY(client.IsConnected());
	QCOMPARE(client.GetExtension(), extension);

	// Data that are compressed well and data that are not, around the sizes of the windows and of the buffers
	QRandomGenerator random(1);
	QByteArrayList texts;
	for (const int size : {1, 900, 2047, 2048, 2049, 4095, 4096, 4097, 32768, 65536, 70000, 300000, 2000000}){
		for (const int letters : {1, 8, 64}){
			QByteArray text;
			text.reserve(size);
			for (int index = 0; index < size; ++index){
				text.append(char('0' + random.bounded(letters)));
			}
			// Not special in JSON
			text.replace('\\', '_');
			texts.append(text);
		}
	}

	QVERIFY(client.Send(R"({"type":"start","id":"first"})"));
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);

	for (const QByteArray& text : texts){
		QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), text), 1);
	}
	for (const QByteArray& text : texts){
		const QByteArray expected = R"({"type":"next","id":"first","payload":")" + text + "\"}";
		const bool isReceived = (client.Receive() == expected);
		QVERIFY2(isReceived, qPrintable(QString::number(text.size())));
	}

	for (const QByteArray& text : texts){
		const QByteArray message = R"({"type":"stop","id":")" + text + "\"}";
		QVERIFY(client.Send(message));
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetMessages().size(), texts.size() + 1, s_timeoutMs);
	QVERIFY(server.webSocketServlet->GetMessages().mid(1) == texts);
}


void CBeastServerWebSocketTest::MessagesAreCompressedTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetBoolAttr("WebSocketCompression", true); });

	QTcpSocket socket;
	QVERIFY(Exchange(socket, server.port, CreateHandshake("Sec-WebSocket-Extensions: permessage-deflate\r\n")).contains("permessage-deflate"));
	const QByteArray start = R"({"type":"start","id":"1"})";
	socket.write(QByteArray::fromHex("81") + char(0x80 | start.size()) + QByteArray(4, '\0') + start);
	QVERIFY(socket.waitForBytesWritten(s_timeoutMs));
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);

	// The first byte of a frame: 0x81 is a text, 0xc1 a compressed one
	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), QByteArray(100000, 'a')), 1);
	QTRY_VERIFY_WITH_TIMEOUT(socket.bytesAvailable() > 0, s_timeoutMs);
	QTest::qWait(100);
	const QByteArray big = socket.readAll();
	QCOMPARE(quint8(big[0]), quint8(0xc1));
	QVERIFY2(big.size() < 1000, qPrintable(QString::number(big.size())));
}


// The default until Boost is updated, see NetworkSettings::isCompressionEnabled
void CBeastServerWebSocketTest::CompressionOffTest()
{
	BeastTestServer server;

	QTcpSocket socket;
	const QByteArray answer = Exchange(socket, server.port, CreateHandshake("Sec-WebSocket-Extensions: permessage-deflate\r\n"));
	QVERIFY(answer.startsWith("HTTP/1.1 101"));
	QVERIFY(!answer.contains("permessage-deflate"));
}


// The limit is that of the unpacked message: 5 MB of one letter are about 10 KB on the wire
void CBeastServerWebSocketTest::TooBigCompressedMessageClosesConnectionTest()
{
	BeastTestServer server([](BeastTestServer& self){
		self.GetServer().SetBoolAttr("WebSocketCompression", true);
		self.GetServer().SetIntAttr("MaxMessageSize", 1000000);
	});
	CompressingTestClient client(server.port, true);
	QVERIFY(client.IsConnected());

	const QByteArray smaller = R"({"type":"start","id":")" + QByteArray(900000, 'a') + "\"}";
	QVERIFY(client.Send(smaller));
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);

	const QByteArray bigger = R"({"type":"start","id":")" + QByteArray(5000000, 'b') + "\"}";
	const bool isSent = client.Send(bigger);
	QVERIFY(client.Receive().isEmpty());
	if (isSent){
		// The connection of a client that is still sending is broken before it can read the code
		QCOMPARE(client.GetCloseCode(), int(QWebSocketProtocol::CloseCodeTooMuchData));
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 0, s_timeoutMs);
}


// Its data do not fill the memory of the server, the other clients get theirs
void CBeastServerWebSocketTest::ClientThatDoesNotReadIsDisconnectedTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetIntAttr("SendQueueLimit", 4000000); });

	QTcpSocket silent;
	silent.setReadBufferSize(1024);
	QVERIFY(Exchange(silent, server.port, CreateHandshake()).startsWith("HTTP/1.1 101"));
	// {"type":"start","id":"1"}, masked with zeros
	const QByteArray start = R"({"type":"start","id":"1"})";
	silent.write(QByteArray::fromHex("81") + char(0x80 | start.size()) + QByteArray(4, '\0') + start);
	QVERIFY(silent.waitForBytesWritten(s_timeoutMs));
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);

	WebSocketTestClient reader(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(reader.IsConnected(), s_timeoutMs);
	reader.Send("start", "2");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 2, s_timeoutMs);

	int published = 0;
	QElapsedTimer timer;
	timer.start();
	while ((server.webSocketServlet->GetSubscriptionCount() == 2) && (timer.elapsed() < 30000)){
		server.webSocketServlet->Publish(server.GetServer(), QByteArray(500000, 'x'));
		++published;
		QTRY_COMPARE_WITH_TIMEOUT(reader.payloads.size(), published, s_timeoutMs);
	}

	QCOMPARE(server.webSocketServlet->GetSubscriptionCount(), 1);
	QCOMPARE(server.GetServer().GetConnectionCount(), 1);
	QVERIFY(reader.IsConnected());
}


void CBeastServerWebSocketTest::SendBeforeWriteTest()
{
	imtbeast::NetworkSettings settings;
	settings.sendQueueLimit = 1024;
	CBurstManager manager(settings, 1);
	auto& network = manager.GetNetwork();
	QString error;
	QVERIFY2(network.Listen(QHostAddress::LocalHost, 0, 0, error), qPrintable(error));
	manager.StartAccepting({});
	QTcpSocket client;
	Exchange(client, network.GetPort(imtbeast::CNetworkServer::PR_MAIN), CreateHandshake());
	// One message is reserved for the writer, two fit behind it.
	QTRY_COMPARE_WITH_TIMEOUT(manager.retainedCount.load(), 3, s_timeoutMs);
	QTRY_COMPARE_WITH_TIMEOUT(network.GetConnectionCount(), 0, s_timeoutMs);
}


// Two messages that are bigger than the limit together: the first one is on its way and does not count
void CBeastServerWebSocketTest::BigMessagesOfReadingClientTest()
{
	BeastTestServer server;
	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);
	client.Send("start", "1");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);

	const QByteArray data(9000000, 'x');
	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), data), 1);
	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), data), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads.size(), 2, 30000);
	QVERIFY(client.IsConnected());
}


void CBeastServerWebSocketTest::MemoryOfWaitingMessagesTest_data()
{
	QTest::addColumn<bool>("isQuery");

	QTest::newRow("messages") << false;
	// They do not wait in the session but for a worker
	QTest::newRow("queries") << true;
}


// The server stops reading before the messages of one client fill its memory, and goes on when they are processed
void CBeastServerWebSocketTest::MemoryOfWaitingMessagesTest()
{
	QFETCH(bool, isQuery);

	constexpr int messageCount = 40;
	constexpr int messageSize = 900000;

	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetIntAttr("MaxMessageSize", 1000000); });
	server.webSocketServlet->areQueriesTaken = true;
	server.webSocketServlet->processingMs = isQuery ? 0 : 1500;

	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);
	const QString text(messageSize, QLatin1Char('a'));
	for (int index = 0; index < messageCount; ++index){
		client.socket.sendTextMessage(isQuery
					? QStringLiteral(R"({"type":"query","id":"%1","payload":{"data":"%2"}})").arg(index).arg(text)
					: QStringLiteral(R"({"type":"stop","id":"%1"})").arg(text));
	}

	// Most of the data stay with the client. The system takes some of them, too
	QTest::qWait(1000);
	QVERIFY2(client.socket.bytesToWrite() > qint64(messageCount) * messageSize / 2, qPrintable(QString::number(client.socket.bytesToWrite())));

	server.webSocketServlet->processingMs = 0;
	if (isQuery){
		QVERIFY2(server.webSocketServlet->GetTakenQueryCount() <= 2, qPrintable(QString::number(server.webSocketServlet->GetTakenQueryCount())));
		for (int index = 0; index < messageCount; ++index){
			QTRY_VERIFY_WITH_TIMEOUT(server.webSocketServlet->GetTakenQueryCount() > 0, s_timeoutMs);
			QVERIFY(server.webSocketServlet->AnswerTakenQuery(server.GetServer()));
		}
		QTRY_COMPARE_WITH_TIMEOUT(client.messages.size(), messageCount, s_timeoutMs);
	}
	else{
		QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetMessages().size(), messageCount, 30000);
	}
}


void CBeastServerWebSocketTest::ClientStatusTest()
{
	CStatusObserver observer;
	BeastTestServer server;
	QVERIFY(server.GetServer().AttachObserver(&observer));

	{
		WebSocketTestClient anonymous(server.port);
		QTRY_VERIFY_WITH_TIMEOUT(anonymous.IsConnected(), s_timeoutMs);
		anonymous.socket.sendTextMessage(R"({"type":"connection_init"})");
		QTRY_COMPARE_WITH_TIMEOUT(anonymous.payloads, QStringList{"ack"}, s_timeoutMs);
	}
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 0, s_timeoutMs);

	auto firstPtr = std::make_unique<WebSocketTestClient>(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(firstPtr->IsConnected(), s_timeoutMs);
	firstPtr->Init("agent");
	QTRY_COMPARE_WITH_TIMEOUT(observer.GetChanges(), QStringList{"Login agent"}, s_timeoutMs);

	// The client connects again before the server has noticed the end of its first connection
	WebSocketTestClient second(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(second.IsConnected(), s_timeoutMs);
	second.Init("agent");
	QTRY_COMPARE_WITH_TIMEOUT(observer.GetChanges().size(), 2, s_timeoutMs);
	firstPtr.reset();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 1, s_timeoutMs);
	QTest::qWait(200);
	QCOMPARE(observer.GetChanges(), QStringList({"Login agent", "Login agent"}));
	QVERIFY(server.SendToClient("agent", "request"));
	QTRY_VERIFY_WITH_TIMEOUT(second.payloads.contains("request"), s_timeoutMs);

	second.socket.abort();
	QTRY_COMPARE_WITH_TIMEOUT(observer.GetChanges(), QStringList({"Login agent", "Login agent", "Logout agent"}), s_timeoutMs);
	QVERIFY(!server.SendToClient("agent", "request"));

	server.GetServer().DetachObserver(&observer);
}


// A server has subscribed at its client, as Agentino at an agent: the client that has connected again gets the subscription again
void CBeastServerWebSocketTest::SubscriptionsOfReturnedClientTest()
{
	BeastTestServer server;
	TSimModelComponentPtr<imtclientgql::CSubscriptionManagerComp> manager;
	manager->SetRef("RequestManager", *server.serverPtr);
	manager->SetRef("WebLoginStatus", *server.serverPtr);
	manager->SetRef("ProtocolEngine", server.webSocketEngine);
	manager->InitComponent();

	const auto connectClient = [&server](){
		auto retVal = std::make_unique<WebSocketTestClient>(server.port);
		(void)QTest::qWaitFor([&retVal](){ return retVal->IsConnected(); }, s_timeoutMs);
		retVal->Init("agent");

		return retVal;
	};
	const auto countStarts = [](const WebSocketTestClient& client){
		return client.messages.filter(QStringLiteral("\"start\"")).size();
	};

	std::unique_ptr<WebSocketTestClient> clientPtr = connectClient();
	QTRY_COMPARE_WITH_TIMEOUT(clientPtr->payloads.filter("ack").size(), 1, s_timeoutMs);

	imtgql::CGqlRequest request(imtgql::IGqlRequest::RT_SUBSCRIPTION, "OnTest");
	request.SetGqlContext(imtgql::IGqlContextSharedPtr(new imtgql::CGqlContext));
	request.SetHeader("clientid", "agent");
	CTestSubscriptionClient subscriptionClient;
	const QByteArray subscriptionId = manager->RegisterSubscription(request, subscriptionClient);
	QVERIFY(!subscriptionId.isEmpty());
	QTRY_COMPARE_WITH_TIMEOUT(countStarts(*clientPtr), 1, s_timeoutMs);

	clientPtr = connectClient();
	QTRY_COMPARE_WITH_TIMEOUT(countStarts(*clientPtr), 1, s_timeoutMs);
	QVERIFY(clientPtr->messages.filter("start").first().contains(QString::fromUtf8(subscriptionId)));

	manager->UnregisterSubscription(subscriptionId, subscriptionClient);

	// The manager does not wait in its destructor for a notification of another thread: the last one has to be over
	CStatusObserver observer;
	QVERIFY(server.GetServer().AttachObserver(&observer));
	clientPtr.reset();
	QTRY_COMPARE_WITH_TIMEOUT(observer.GetChanges(), QStringList{"Logout agent"}, s_timeoutMs);
	server.GetServer().DetachObserver(&observer);
}


// The clients come and leave together and the observer is slow: a model joins the changes that overlap to one
void CBeastServerWebSocketTest::StatusOfManyClientsTest()
{
	constexpr int clientCount = 30;

	CStatusObserver observer;
	observer.updateMs = 5;
	BeastTestServer server;
	QVERIFY(server.GetServer().AttachObserver(&observer));

	std::vector<std::unique_ptr<WebSocketTestClient>> clients;
	for (int index = 0; index < clientCount; ++index){
		clients.push_back(std::make_unique<WebSocketTestClient>(server.port));
	}
	QTRY_VERIFY_WITH_TIMEOUT(std::all_of(clients.begin(), clients.end(), [](const auto& clientPtr){ return clientPtr->IsConnected(); }), s_timeoutMs);

	for (int index = 0; index < clientCount; ++index){
		clients[index]->Init(QString::number(index));
	}
	QTRY_COMPARE_WITH_TIMEOUT(observer.GetChanges().size(), clientCount, s_timeoutMs);
	for (const auto& clientPtr : clients){
		clientPtr->socket.abort();
	}
	QTRY_COMPARE_WITH_TIMEOUT(observer.GetChanges().size(), 2 * clientCount, s_timeoutMs);

	const QStringList changes = observer.GetChanges();
	for (int index = 0; index < clientCount; ++index){
		const qsizetype login = changes.indexOf(QStringLiteral("Login %1").arg(index));
		const qsizetype logout = changes.indexOf(QStringLiteral("Logout %1").arg(index));
		QVERIFY2((login >= 0) && (login < logout), qPrintable(QString::number(index)));
	}

	server.GetServer().DetachObserver(&observer);
}


void CBeastServerWebSocketTest::ConnectionsLimitTest()
{
	BeastTestServer server([](BeastTestServer& self){ self.GetServer().SetIntAttr("ConnectionsLimit", 2); });
	WebSocketTestClient first(server.port);
	auto secondPtr = std::make_unique<WebSocketTestClient>(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(first.IsConnected() && secondPtr->IsConnected(), s_timeoutMs);

	QTcpSocket third;
	QVERIFY(Exchange(third, server.port, CreateHandshake()).isEmpty());

	secondPtr.reset();
	QTRY_COMPARE_WITH_TIMEOUT(server.GetServer().GetConnectionCount(), 1, s_timeoutMs);
	WebSocketTestClient fourth(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(fourth.IsConnected(), s_timeoutMs);
}


// A limit of 0 would close all connections, a negative one would be no limit
void CBeastServerWebSocketTest::InvalidLimitsTest()
{
	BeastTestServer server([](BeastTestServer& self){
		for (const QByteArray& id : {"ConnectionsLimit", "NetworkThreads", "HttpThreads", "BodyThreads", "MessageThreads"}){
			self.GetServer().SetIntAttr(id, 0);
		}
		for (const QByteArray& id : {"MaxMessageSize", "SendQueueLimit", "RequestInactivityTimeoutMs", "KeepAliveTimeoutMs", "RequestProcessingTimeoutMs"}){
			self.GetServer().SetIntAttr(id, -1);
		}
	});

	QTcpSocket socket;
	QVERIFY(Exchange(socket, server.port, "GET /path HTTP/1.1\r\nHost: a\r\n\r\n").startsWith("HTTP/1.1 200"));

	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);
	client.Send("start", "1");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);

	// The default limit of 16 MB is used
	client.Send("stop", QString(17000000, QLatin1Char('a')));
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::UnconnectedState, 30000);
}


void CBeastServerWebSocketTest::FailureInMessageThreadTest()
{
	imtbeast::CConnectionManager manager(imtbeast::NetworkSettings(), 1);
	std::atomic<int> warningCount{0};
	connect(&manager, &imtbeast::CConnectionManager::WarningOccurred, this, [&warningCount](const QString&){ ++warningCount; }, Qt::DirectConnection);

	std::atomic<bool> isNextCalled{false};
	manager.RunBlocking([](){ throw std::runtime_error("test"); });
	manager.RunBlocking([](){ throw 1; });
	manager.RunBlocking([&isNextCalled](){ isNextCalled = true; });
	QTRY_VERIFY_WITH_TIMEOUT(isNextCalled, s_timeoutMs);
	QCOMPARE(warningCount.load(), 2);
}


// The load that ends imthttp::CWebSocketServerComp (ImtCore#1482), with a publisher that sends all the time
void CBeastServerWebSocketTest::ClientsLeaveWhileMessagesAreProcessedTest()
{
	BeastTestServer server;

	std::atomic<bool> isStopped{false};
	std::atomic<int> sentCount{0};
	std::thread publisher([&server, &isStopped, &sentCount](){
		while (!isStopped){
			sentCount += server.webSocketServlet->Publish(server.GetServer(), "data");
			QThread::usleep(200);
		}
	});

	bool isPassed = true;
	for (int round = 0; isPassed && (round < 15); ++round){
		std::vector<std::unique_ptr<WebSocketTestClient>> clients;
		for (int index = 0; index < 8; ++index){
			clients.push_back(std::make_unique<WebSocketTestClient>(server.port));
		}
		isPassed = isPassed && QTest::qWaitFor([&clients](){ return std::all_of(clients.begin(), clients.end(), [](const auto& clientPtr){ return clientPtr->IsConnected(); }); }, s_timeoutMs);

		for (const auto& clientPtr : clients){
			clientPtr->Init("client");
			for (int message = 0; message < 200; ++message){
				clientPtr->Send("start", QString::number(message));
			}
			clientPtr->socket.flush();
		}
		// On a busy machine the publisher can start late: all clients of all rounds were gone before it sent anything
		isPassed = isPassed && QTest::qWaitFor([&server, &sentCount](){ return (server.webSocketServlet->GetSubscriptionCount() > 0) && (sentCount > 0); }, s_timeoutMs);

		for (const auto& clientPtr : clients){
			clientPtr->socket.abort();
		}
		isPassed = isPassed && QTest::qWaitFor([&server](){ return (server.webSocketServlet->GetSubscriptionCount() == 0) && (server.GetServer().GetConnectionCount() == 0); }, s_timeoutMs);
	}

	isStopped = true;
	publisher.join();
	QVERIFY(isPassed);
	QVERIFY(sentCount > 0);

	WebSocketTestClient client(server.port);
	QTRY_VERIFY_WITH_TIMEOUT(client.IsConnected(), s_timeoutMs);
	client.Send("start", "last");
	QTRY_COMPARE_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount(), 1, s_timeoutMs);
	QCOMPARE(server.webSocketServlet->Publish(server.GetServer(), "end"), 1);
	QTRY_COMPARE_WITH_TIMEOUT(client.payloads, QStringList{"end"}, s_timeoutMs);
}


void CBeastServerWebSocketTest::ServerIsDestroyedWithBusyClientsTest()
{
	for (int round = 0; round < 5; ++round){
		BeastTestServer server;
		server.webSocketServlet->processingMs = 5;

		std::vector<std::unique_ptr<WebSocketTestClient>> clients;
		for (int index = 0; index < 8; ++index){
			clients.push_back(std::make_unique<WebSocketTestClient>(server.port));
		}
		QTRY_VERIFY_WITH_TIMEOUT(std::all_of(clients.begin(), clients.end(), [](const auto& clientPtr){ return clientPtr->IsConnected(); }), s_timeoutMs);
		for (const auto& clientPtr : clients){
			for (int message = 0; message < 200; ++message){
				clientPtr->Send("start", QString::number(message));
			}
		}
		QTRY_VERIFY_WITH_TIMEOUT(server.webSocketServlet->GetSubscriptionCount() > 8, s_timeoutMs);

		QElapsedTimer timer;
		timer.start();
		server.Destroy();
		QVERIFY2(timer.elapsed() < 9000, qPrintable(QString::number(timer.elapsed())));

		// The publishers keep no request of the server that is gone
		QCOMPARE(server.webSocketServlet->GetSubscriptionCount(), 0);
	}
}


I_ADD_TEST(CBeastServerWebSocketTest);


