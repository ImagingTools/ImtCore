// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttConformanceTest.h"
#include <QtCore/QElapsedTimer>
#include <QtCore/QCoreApplication>
#include <QtCore/QSemaphore>
#include <QtCore/QSet>
#include <QtNetwork/QTcpSocket>
#include <icomp/TSimComponentWrap.h>
#include <imtmqtt/CMqttBroker.h>
#include <imtmqtt/CMqttMemoryRetainedStoreComp.h>
#include <imtmqtt/IMqttAuthorizer.h>
#include <imtmqtt/IMqttAuthenticator.h>
#include <atomic>

using namespace imtmqtt;

// Independent raw-wire fixtures: no production packet encoder or decoder.
class CMqttRawClient
{
public:
	QTcpSocket socket;
	QByteArray buffer;
	bool Connect(quint16 port)
	{
		socket.connectToHost(QHostAddress::LocalHost, port);
		return socket.waitForConnected(2000);
	}
	void Send(const QByteArray& hex) { socket.write(QByteArray::fromHex(hex)); }
	QByteArray Receive(int timeout = 3000)
	{
		QElapsedTimer timer;
		timer.start();
		while(timer.elapsed() < timeout){
			QCoreApplication::processEvents();
			buffer += socket.readAll();
			// Independent remaining-length reader, including multi-byte lengths.
			quint32 remaining = 0;
			quint32 multiplier = 1;
			for(int offset = 1; offset <= 4 && offset < buffer.size(); ++offset){
				const auto byte = static_cast<quint8>(buffer.at(offset));
				remaining += (byte & 0x7f) * multiplier;
				if(!(byte & 0x80)){
					const qsizetype size = offset + 1 + remaining;
					if(size <= buffer.size()){
						const QByteArray frame = buffer.left(size);
						buffer.remove(0, size);
						return frame.toHex();
					}
					break;
				}
				if(offset == 4) return {};
				multiplier *= 128;
			}
			if(socket.state() == QAbstractSocket::UnconnectedState) break;
			QTest::qWait(2);
		}
		return {};
	}
	bool Login(quint16 port, const QByteArray& idHex, bool clean = true, bool present = false)
	{
		if(!Connect(port)) return false;
		const QByteArray id = QByteArray::fromHex(idHex);
		QByteArray frame = QByteArray::fromHex("100000044d515454040200000000");
		frame[1] = char(12 + id.size());
		frame[9] = clean ? char(2) : char(0);
		frame[13] = char(id.size());
		frame += id;
		socket.write(frame);
		return Receive() == (present ? "20020100" : "20020000");
	}
};

static CMqttBrokerConfig TestConfig()
{
	CMqttBrokerConfig config;
	config.isAnonymousAllowed = true;
	config.threadCount = 2;
	config.connectTimeoutMs = 1000;
	return config;
}

class CMqttCountingSink: public IMqttMessageSink
{
public:
	mutable std::atomic<int> calls{0};
	std::atomic<bool> fail{false};
	SinkResult ProcessMessage(const CMqttClientInfo&, const CMqttMessage&) const override
	{
		++calls;
		return fail.load() ? SR_FAILED : SR_ACCEPTED;
	}
};

void CMqttConformanceTest::InvalidConnect_data()
{
	QTest::addColumn<QByteArray>("frame");
	QTest::addColumn<QByteArray>("reply");
	QTest::newRow("first-packet-ping") << QByteArray("c000") << QByteArray();
	QTest::newRow("reserved-fixed-header") << QByteArray("110d00044d51545404020000000161") << QByteArray();
	QTest::newRow("reserved-connect-flag") << QByteArray("100d00044d51545404030000000161") << QByteArray();
	QTest::newRow("bad-protocol-name") << QByteArray("100d00044e51545404020000000161") << QByteArray();
	QTest::newRow("unsupported-version") << QByteArray("100700044d51545405") << QByteArray("20020001");
	QTest::newRow("empty-persistent-id") << QByteArray("100c00044d515454040000000000") << QByteArray("20020002");
	QTest::newRow("password-without-username") << QByteArray("101000044d51545404420000000161000170") << QByteArray();
	QTest::newRow("invalid-utf8-client-id") << QByteArray("100d00044d515454040200000001ff") << QByteArray();
	QTest::newRow("malformed-remaining-length") << QByteArray("108080808001") << QByteArray();
	QTest::newRow("will-fields-absent") << QByteArray("100c00044d515454040600000000") << QByteArray();
	QTest::newRow("will-retain-without-will") << QByteArray("100d00044d51545404220000000161") << QByteArray();
	QTest::newRow("will-qos-without-will") << QByteArray("100d00044d515454040a0000000161") << QByteArray();
	QTest::newRow("will-qos3") << QByteArray("100d00044d515454041e0000000161") << QByteArray();
	QTest::newRow("extra-absent-flag-field") << QByteArray("100f00044d515454040200000001610000") << QByteArray();
	QTest::newRow("username-absent") << QByteArray("100d00044d51545404820000000161") << QByteArray();
	QTest::newRow("password-absent") << QByteArray("101000044d51545404c20000000161000175") << QByteArray();
	QTest::newRow("username-invalid-utf8") << QByteArray("101000044d515454048200000001610001ff") << QByteArray();
	QTest::newRow("will-invalid-utf8") << QByteArray("101300044d515454040600000001610001ff000178") << QByteArray();
	for(int flags = 1; flags <= 15; ++flags){
		QByteArray raw = QByteArray::fromHex("100d00044d51545404020000000161");
		raw[0] = char(0x10 | flags);
		const QByteArray row = QByteArray("connect-flags-") + QByteArray::number(flags);
		QTest::newRow(row.constData()) << raw.toHex() << QByteArray();
	}
}

void CMqttConformanceTest::InvalidConnect()
{
	QFETCH(QByteArray, frame);
	QFETCH(QByteArray, reply);
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	client.Send(frame);
	QCOMPARE(client.Receive(), reply);
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(broker.GetConnectionCount(), 0);
}

void CMqttConformanceTest::ConnectAndPing()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	// Empty clean-session identifier is accepted and assigned by the broker.
	client.Send("100c00044d515454040200000000");
	QCOMPARE(client.Receive(), QByteArray("20020000"));
	QCOMPARE(broker.GetConnectedClients().size(), qsizetype(1));
	QVERIFY(!broker.GetConnectedClients().first().GetClientId().isEmpty());
	client.Send("c000");
	QCOMPARE(client.Receive(), QByteArray("d000"));
	client.Send("e000");
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(broker.GetSessionCount(), 0);
}

void CMqttConformanceTest::DuplicateConnect()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	client.Send("100d00044d51545404020000000161");
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
}

void CMqttConformanceTest::KeepAlive()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	client.Send("100d00044d51545404020001000161");
	QCOMPARE(client.Receive(), QByteArray("20020000"));
	QTest::qWait(500);
	client.Send("c000");
	QCOMPARE(client.Receive(), QByteArray("d000"));
	QTest::qWait(500);
	QCOMPARE(client.socket.state(), QAbstractSocket::ConnectedState);
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::UnconnectedState, 3000);
}

void CMqttConformanceTest::ConnectTimeout()
{
	CMqttBrokerConfig config = TestConfig();
	config.connectTimeoutMs = 200;
	CMqttBroker broker(config);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::UnconnectedState, 3000);
}

void CMqttConformanceTest::SubscriptionAndQos()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient subscriber, publisher;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	QVERIFY(publisher.Login(broker.GetListeningPort(), "70"));
	// Subscribe a at QoS 1; publisher sends at QoS 2 -> delivery QoS 1.
	subscriber.Send("8206000100016101");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000101"));
	publisher.Send("3406000161002a78");
	QCOMPARE(publisher.Receive(), QByteArray("5002002a"));
	const QByteArray delivery = subscriber.Receive();
	QVERIFY(delivery.startsWith("3206000161"));
	QCOMPARE(delivery.right(2), QByteArray("78"));
	subscriber.Send("4002" + delivery.mid(10, 4));
	publisher.Send("6202002a");
	QCOMPARE(publisher.Receive(), QByteArray("7002002a"));
	// Unknown unsubscribe must still get UNSUBACK.
	subscriber.Send("a2050002000162");
	QCOMPARE(subscriber.Receive(), QByteArray("b0020002"));
	subscriber.Send("a2050003000161");
	QCOMPARE(subscriber.Receive(), QByteArray("b0020003"));
	publisher.Send("300400016179");
	QVERIFY(subscriber.Receive(150).isEmpty());
}

void CMqttConformanceTest::IncomingQos2()
{
	CMqttCountingSink sink;
	CMqttBroker broker(TestConfig());
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient publisher;
	QVERIFY(publisher.Login(broker.GetListeningPort(), "70", false));
	publisher.Send("3406000161002a78");
	QCOMPARE(publisher.Receive(), QByteArray("5002002a"));
	publisher.Send("3c06000161002a78");
	QCOMPARE(publisher.Receive(), QByteArray("5002002a"));
	QCOMPARE(sink.calls.load(), 1);
	publisher.Send("6202002a");
	QCOMPARE(publisher.Receive(), QByteArray("7002002a"));
	publisher.Send("6202002a");
	QCOMPARE(publisher.Receive(), QByteArray("7002002a"));
	publisher.Send("3406000161002a79");
	QCOMPARE(publisher.Receive(), QByteArray("5002002a"));
	QCOMPARE(sink.calls.load(), 2);
}

void CMqttConformanceTest::SinkFailure_data()
{
	QTest::addColumn<bool>("ackAfterSink");
	QTest::newRow("durable-ack") << true;
	QTest::newRow("early-ack") << false;
}

void CMqttConformanceTest::SinkFailure()
{
	QFETCH(bool, ackAfterSink);
	CMqttCountingSink sink;
	sink.fail = true;
	CMqttBrokerConfig config = TestConfig();
	config.isAckAfterSink = ackAfterSink;
	CMqttBroker broker(config);
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient publisher;
	QVERIFY(publisher.Login(broker.GetListeningPort(), "70"));
	publisher.Send("3206000161000178");
	QCOMPARE(publisher.Receive(), ackAfterSink ? QByteArray() : QByteArray("40020001"));
	QTRY_COMPARE(sink.calls.load(), 1);
	if(ackAfterSink) QTRY_COMPARE(publisher.socket.state(), QAbstractSocket::UnconnectedState);
	else QCOMPARE(publisher.socket.state(), QAbstractSocket::ConnectedState);
}

void CMqttConformanceTest::RetainedAndWill()
{
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 100));
	retained.InitComponent();
	CMqttBroker broker(TestConfig());
	broker.SetRetainedStore(&retained);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	// CONNECT c with retained QoS 0 Will topic a, payload x.
	CMqttRawClient publisher;
	QVERIFY(publisher.Connect(broker.GetListeningPort()));
	publisher.Send("101300044d51545404260000000163000161000178");
	QCOMPARE(publisher.Receive(), QByteArray("20020000"));
	publisher.socket.abort();
	QTRY_COMPARE(retained.GetRetainedMessageCount(), 1);
	CMqttRawClient subscriber;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	subscriber.Send("8206000100016100");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000100"));
	QCOMPARE(subscriber.Receive(), QByteArray("310400016178"));
	// Replacement retained sent to current subscribers has retain flag clear.
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "y", 0, true)));
	QCOMPARE(subscriber.Receive(), QByteArray("300400016179"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", QByteArray(), 0, true)));
	QCOMPARE(subscriber.Receive(), QByteArray("3003000161"));
	QCOMPARE(retained.GetRetainedMessageCount(), 0);
}

void CMqttConformanceTest::CleanSessionReset()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient old;
	QVERIFY(old.Login(broker.GetListeningPort(), "61", false));
	old.Send("8206000100016101");
	QCOMPARE(old.Receive(), QByteArray("9003000101"));
	old.Send("e000");
	QTRY_VERIFY(!broker.IsClientConnected("a"));
	QCOMPARE(broker.GetSessionCount(), 1);
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "queued", 1)));
	CMqttRawClient clean;
	QVERIFY(clean.Login(broker.GetListeningPort(), "61", true));
	QVERIFY(clean.Receive(150).isEmpty());
	clean.Send("e000");
	QTRY_COMPARE(broker.GetSessionCount(), 0);
}

void CMqttConformanceTest::ServerOnlyPackets_data()
{
	QTest::addColumn<QByteArray>("frame");
	QTest::newRow("CONNACK") << QByteArray("20020000");
	QTest::newRow("SUBACK") << QByteArray("9003000100");
	QTest::newRow("UNSUBACK") << QByteArray("b0020001");
	QTest::newRow("PINGRESP") << QByteArray("d000");
	QTest::newRow("QoS-3") << QByteArray("360400016178");
	QTest::newRow("wildcard-publish") << QByteArray("300400012378");
}

void CMqttConformanceTest::ServerOnlyPackets()
{
	QFETCH(QByteArray, frame);
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	client.Send(frame);
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
}

void CMqttConformanceTest::PacketSizeLimit()
{
	CMqttBrokerConfig config = TestConfig();
	config.maxPacketSize = 32;
	CMqttBroker broker(config);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	// Header alone declares a frame larger than the limit; do not wait for payload.
	client.Send("3020");
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
}

void CMqttConformanceTest::TakeoverWill()
{
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 100));
	retained.InitComponent();
	CMqttBroker broker(TestConfig());
	broker.SetRetainedStore(&retained);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient old, replacement;
	QVERIFY(old.Connect(broker.GetListeningPort()));
	old.Send("101300044d51545404260000000163000161000178");
	QCOMPARE(old.Receive(), QByteArray("20020000"));
	QVERIFY(replacement.Login(broker.GetListeningPort(), "63"));
	QTRY_COMPARE(old.socket.state(), QAbstractSocket::UnconnectedState);
	QTRY_COMPARE(retained.GetRetainedMessageCount(), 1);
	QVERIFY(broker.IsClientConnected("c"));
	QCOMPARE(broker.GetConnectionCount(), 1);
}


void CMqttConformanceTest::MalformedConnectedPacket_data()
{
	QTest::addColumn<QByteArray>("frame");
	QTest::newRow("type-zero") << QByteArray("0000");
	QTest::newRow("type-fifteen") << QByteArray("f000");
	QTest::newRow("ping-flags") << QByteArray("c100");
	QTest::newRow("ping-extra-data") << QByteArray("c00100");
	QTest::newRow("disconnect-extra-data") << QByteArray("e00100");
	QTest::newRow("publish-qos3") << QByteArray("360400016178");
	QTest::newRow("publish-qos0-dup") << QByteArray("380400016178");
	QTest::newRow("publish-empty-topic") << QByteArray("30020000");
	QTest::newRow("publish-wildcard") << QByteArray("300300012b");
	QTest::newRow("publish-embedded-nul") << QByteArray("30050003610062");
	QTest::newRow("publish-surrogate") << QByteArray("30050003eda080");
	QTest::newRow("publish-overlong") << QByteArray("30040002c0af");
	QTest::newRow("publish-zero-id") << QByteArray("3206000161000078");
	QTest::newRow("puback-zero-id") << QByteArray("40020000");
	QTest::newRow("pubrec-extra-byte") << QByteArray("5003000100");
	QTest::newRow("pubrel-flags") << QByteArray("60020001");
	QTest::newRow("pubcomp-short") << QByteArray("700101");
	QTest::newRow("subscribe-empty") << QByteArray("82020001");
	QTest::newRow("subscribe-invalid-filter") << QByteArray("820800010003612b6200");
	QTest::newRow("subscribe-reserved-qos") << QByteArray("8206000100016180");
	QTest::newRow("subscribe-zero-id") << QByteArray("8206000000016100");
	QTest::newRow("unsubscribe-empty") << QByteArray("a2020001");
	QTest::newRow("unsubscribe-invalid-filter") << QByteArray("a20700010003612b62");
	QTest::newRow("unsubscribe-zero-id") << QByteArray("a2050000000161");
	QTest::newRow("subscribe-invalid-utf8") << QByteArray("820600010001ff00");
	QTest::newRow("unsubscribe-invalid-utf8") << QByteArray("a20500010001ff");
	// Every invalid low nibble for valid connected-state fixed-header types.
	const QList<QByteArray> valid = {"40020001", "50020001", "62020001", "70020001",
		"8206000100016100", "a2050001000161", "c000", "e000"};
	for(const auto& hex : valid){
		const auto packet = QByteArray::fromHex(hex);
		const quint8 first = static_cast<quint8>(packet.at(0));
		for(int flags = 0; flags <= 15; ++flags){
			if(flags == (first & 0x0f)) continue;
			QByteArray invalid = packet;
			invalid[0] = char((first & 0xf0) | flags);
			const auto row = QByteArray("fixed-flags-") + QByteArray::number(first >> 4) + "-" + QByteArray::number(flags);
			QTest::newRow(row.constData()) << invalid.toHex();
		}
	}
}

void CMqttConformanceTest::MalformedConnectedPacket()
{
	QFETCH(QByteArray, frame);
	CMqttCountingSink sink;
	CMqttBroker broker(TestConfig());
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	client.Send(frame);
	QCOMPARE(client.Receive(), QByteArray());
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(sink.calls.load(), 0);
}

class CConformanceAuthorizer: public IMqttAuthorizer
{
public:
	bool CanPublish(const CMqttClientInfo&, const QByteArray& topic) const override { return topic == "a"; }
	bool CanSubscribe(const CMqttClientInfo&, const QByteArray& filter) const override { return filter == "a"; }
};

void CMqttConformanceTest::Authorization()
{
	CConformanceAuthorizer authorizer;
	CMqttCountingSink sink;
	CMqttBroker broker(TestConfig());
	broker.SetAuthorizer(&authorizer);
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	// One refused filter must not invalidate an otherwise valid SUBSCRIBE.
	client.Send("820a00010001620100016102");
	QCOMPARE(client.Receive(), QByteArray("900400018002"));
	client.Send("3206000162000178");
	QCOMPARE(client.Receive(), QByteArray());
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(sink.calls.load(), 0);
	CMqttRawClient willClient;
	QVERIFY(willClient.Connect(broker.GetListeningPort()));
	willClient.Send("101300044d51545404060000000163000162000178");
	QCOMPARE(willClient.Receive(), QByteArray("20020005"));
	QTRY_COMPARE(willClient.socket.state(), QAbstractSocket::UnconnectedState);
}

void CMqttConformanceTest::ReconnectOutgoingQos2()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	const auto port = broker.GetListeningPort();
	CMqttRawClient first;
	QVERIFY(first.Login(port, "73", false));
	first.Send("8206000100016102");
	QCOMPARE(first.Receive(), QByteArray("9003000102"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "x", 2)));
	const QByteArray publish = first.Receive();
	QVERIFY(publish.startsWith("3406000161"));
	QCOMPARE(publish.right(2), QByteArray("78"));
	const QByteArray id = publish.mid(10, 4);
	first.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("s"));
	CMqttRawClient second;
	QVERIFY(second.Login(port, "73", false, true));
	QCOMPARE(second.Receive(), QByteArray("3c06000161") + id + "78");
	second.Send("5002" + id);
	QCOMPARE(second.Receive(), QByteArray("6202") + id);
	second.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("s"));
	CMqttRawClient third;
	QVERIFY(third.Login(port, "73", false, true));
	QCOMPARE(third.Receive(), QByteArray("6202") + id);
	third.Send("5002" + id); // repeated PUBREC must repeat PUBREL
	QCOMPARE(third.Receive(), QByteArray("6202") + id);
	third.Send("7002" + id);
	third.Send("c000"); // processing barrier, no queued acknowledgements remain
	QCOMPARE(third.Receive(), QByteArray("d000"));
	third.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("s"));
	CMqttRawClient fourth;
	QVERIFY(fourth.Login(port, "73", false, true));
	QVERIFY(fourth.Receive(150).isEmpty());
}

void CMqttConformanceTest::IncomingQos2Reconnect()
{
	CMqttCountingSink sink;
	CMqttBroker broker(TestConfig());
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	const auto port = broker.GetListeningPort();
	CMqttRawClient first;
	QVERIFY(first.Login(port, "70", false));
	first.Send("3406000161002a78");
	QCOMPARE(first.Receive(), QByteArray("5002002a"));
	first.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("p"));
	CMqttRawClient second;
	QVERIFY(second.Login(port, "70", false, true));
	second.Send("3c06000161002a78");
	QCOMPARE(second.Receive(), QByteArray("5002002a"));
	QCOMPARE(sink.calls.load(), 1);
	second.Send("6202002a");
	QCOMPARE(second.Receive(), QByteArray("7002002a"));
	second.Send("3406000161002a79");
	QCOMPARE(second.Receive(), QByteArray("5002002a"));
	QCOMPARE(sink.calls.load(), 2);
}

void CMqttConformanceTest::MultiByteRemainingLength()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	client.Send("8206000100016100");
	QCOMPARE(client.Receive(), QByteArray("9003000100"));
	const QByteArray payload(125, 'x'); // topic prefix (3) + payload = 128
	const QByteArray frame = QByteArray("308001000161") + payload.toHex();
	client.Send(frame);
	QCOMPARE(client.Receive(), frame);
}

void CMqttConformanceTest::WriteBufferLimit()
{
	CMqttBrokerConfig config = TestConfig();
	config.maxWriteBufferSize = 64;
	CMqttBroker broker(config);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	client.Send("8206000100016100");
	QCOMPARE(client.Receive(), QByteArray("9003000100"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", QByteArray(128, 'x'), 0)));
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
}

class CConformanceAuthenticator: public IMqttAuthenticator
{
public:
	AuthResult result = AR_ACCEPTED;
	AuthResult Authenticate(const CMqttClientInfo&, bool, const QByteArray&) const override { return result; }
};

void CMqttConformanceTest::ConnectReturnCodes_data()
{
	QTest::addColumn<int>("authResult");
	QTest::addColumn<QByteArray>("reply");
	QTest::newRow("accepted") << int(IMqttAuthenticator::AR_ACCEPTED) << QByteArray("20020000");
	QTest::newRow("credentials") << int(IMqttAuthenticator::AR_BAD_CREDENTIALS) << QByteArray("20020004");
	QTest::newRow("denied") << int(IMqttAuthenticator::AR_NOT_AUTHORIZED) << QByteArray("20020005");
	QTest::newRow("identifier") << int(IMqttAuthenticator::AR_IDENTIFIER_REJECTED) << QByteArray("20020002");
	QTest::newRow("unavailable") << int(IMqttAuthenticator::AR_SERVER_UNAVAILABLE) << QByteArray("20020003");
	QTest::newRow("unknown-result") << 99 << QByteArray("20020003");
}

void CMqttConformanceTest::ConnectReturnCodes()
{
	QFETCH(int, authResult);
	QFETCH(QByteArray, reply);
	CConformanceAuthenticator authenticator;
	authenticator.result = static_cast<IMqttAuthenticator::AuthResult>(authResult);
	CMqttBroker broker(TestConfig());
	broker.SetAuthenticator(&authenticator);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	// Username u, password p; refusal always has Session Present = 0.
	client.Send("101300044d51545404c00000000161000175000170");
	QCOMPARE(client.Receive(), reply);
	if(authenticator.result != IMqttAuthenticator::AR_ACCEPTED){
		QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
		QCOMPARE(broker.GetSessionCount(), 0);
	}
}

void CMqttConformanceTest::OrderedOverlappingSubscriptions()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	const auto port = broker.GetListeningPort();
	CMqttRawClient sub, pub;
	QVERIFY(sub.Login(port, "73", false));
	QVERIFY(pub.Login(port, "70"));
	// Both # (QoS 0) and a (QoS 1) match; grant the higher QoS once.
	sub.Send("820a00010001230000016101");
	QCOMPARE(sub.Receive(), QByteArray("900400010001"));
	pub.Send("3206000161000178");
	pub.Send("3206000161000279");
	QCOMPARE(pub.Receive(), QByteArray("40020001"));
	QCOMPARE(pub.Receive(), QByteArray("40020002"));
	const auto first = sub.Receive();
	const auto second = sub.Receive();
	QVERIFY(first.startsWith("3206000161") && first.endsWith("78"));
	QVERIFY(second.startsWith("3206000161") && second.endsWith("79"));
	QVERIFY(first.mid(10, 4) != second.mid(10, 4));
	sub.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("s"));
	CMqttRawClient resumed;
	QVERIFY(resumed.Login(port, "73", false, true));
	QCOMPARE(resumed.Receive(), QByteArray("3a") + first.mid(2));
	QCOMPARE(resumed.Receive(), QByteArray("3a") + second.mid(2));
	resumed.Send("4002" + first.mid(10, 4));
	resumed.Send("4002" + second.mid(10, 4));
	resumed.Send("c000");
	QCOMPARE(resumed.Receive(), QByteArray("d000"));
	// A root wildcard is not a subscription to $SYS topics.
	QVERIFY(broker.PublishMessage(CMqttMessage("$SYS/a", "z", 0)));
	QVERIFY(resumed.Receive(150).isEmpty());
	resumed.Send("820b00020006245359532f2300");
	QCOMPARE(resumed.Receive(), QByteArray("9003000200"));
	QVERIFY(broker.PublishMessage(CMqttMessage("$SYS/a", "z", 0)));
	QCOMPARE(resumed.Receive(), QByteArray("30090006245359532f617a"));
}

class CConformanceFailingRetainedStore: public IMqttRetainedStore
{
public:
	bool SetRetainedMessage(const CMqttMessage&) override { return true; }
	QList<CMqttMessage> GetRetainedMessages(const QByteArray&) const override { return {}; }
	int GetRetainedMessageCount() const override { return 0; }
	bool TryGetRetainedMessages(const QByteArray&, QList<CMqttMessage>&) const override { return false; }
};

void CMqttConformanceTest::TransientRetainedReadFailure()
{
	CConformanceFailingRetainedStore store;
	CMqttBroker broker(TestConfig());
	broker.SetRetainedStore(&store);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	client.Send("8206000100016101");
	QCOMPARE(client.Receive(), QByteArray()); // no SUBACK on transient storage error
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
	CMqttRawClient next;
	QVERIFY(next.Connect(broker.GetListeningPort()));
	next.Send("100d00044d51545404020000000162");
	QCOMPARE(next.Receive(), QByteArray("20020003"));
	QTRY_COMPARE(next.socket.state(), QAbstractSocket::UnconnectedState);
}


void CMqttConformanceTest::ReliableQueueBackpressure_data()
{
	QTest::addColumn<int>("qos");
	QTest::newRow("qos1") << 1;
	QTest::newRow("qos2") << 2;
}

void CMqttConformanceTest::ReliableQueueBackpressure()
{
	QFETCH(int, qos);
	CMqttCountingSink sink;
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 10));
	retained.InitComponent();
	CMqttBrokerConfig config = TestConfig();
	config.maxQueuedMessages = 1;
	config.maxInflightMessages = 1;
	CMqttBroker broker(config);
	broker.SetMessageSink(&sink);
	broker.SetRetainedStore(&retained);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	const auto port = broker.GetListeningPort();
	CMqttRawClient blocked, available, publisher;
	QVERIFY(blocked.Login(port, "62", false));
	blocked.Send("8206000100016101");
	QCOMPARE(blocked.Receive(), QByteArray("9003000101"));
	blocked.Send("e000");
	QTRY_VERIFY(!broker.IsClientConnected("b"));
	// Fill only the offline subscriber. The other subscriber joins later.
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "x", 1, true)));
	QVERIFY(available.Login(port, "73"));
	available.Send("8206000100016101");
	QCOMPARE(available.Receive(), QByteArray("9003000101"));
	const auto replay = available.Receive();
	QVERIFY(replay.startsWith("3306000161") && replay.endsWith("78"));
	available.Send("4002" + replay.mid(10, 4));
	available.Send("c000");
	QCOMPARE(available.Receive(), QByteArray("d000"));
	QVERIFY(!broker.PublishMessage(CMqttMessage("a", "server", 1, true)));
	QVERIFY(publisher.Login(port, "70", false));
	const QByteArray first = qos == 1 ? "3306000161002a79" : "3506000161002a79";
	const QByteArray retry = qos == 1 ? "3b06000161002a79" : "3d06000161002a79";
	const QByteArray ack = qos == 1 ? "4002002a" : "5002002a";
	publisher.Send(first);
	QVERIFY(publisher.Receive().isEmpty());
	QTRY_COMPARE(publisher.socket.state(), QAbstractSocket::UnconnectedState);
	QTRY_VERIFY(!broker.IsClientConnected("p"));
	QCOMPARE(sink.calls.load(), 0);
	QVERIFY(available.Receive(150).isEmpty());
	const auto before = retained.GetRetainedMessages("a");
	QCOMPARE(before.size(), qsizetype(1));
	QCOMPARE(before.first().GetPayload(), QByteArray("x"));
	// Reconnect and free the reliable queue. A retry of the original packet
	// must fan out to both recipients, and only then receive PUBACK/PUBREC.
	CMqttRawClient resumed, retryPublisher;
	QVERIFY(resumed.Login(port, "62", false, true));
	const auto queued = resumed.Receive();
	QVERIFY(queued.startsWith("3206000161") && queued.endsWith("78"));
	resumed.Send("4002" + queued.mid(10, 4));
	resumed.Send("c000");
	QCOMPARE(resumed.Receive(), QByteArray("d000"));
	QVERIFY(retryPublisher.Login(port, "70", false, true));
	retryPublisher.Send(retry);
	QCOMPARE(retryPublisher.Receive(), ack);
	for(auto* recipient : {&available, &resumed}){
		const auto delivery = recipient->Receive();
		QVERIFY(delivery.startsWith("3206000161") && delivery.endsWith("79"));
		recipient->Send("4002" + delivery.mid(10, 4));
	}
	QCOMPARE(sink.calls.load(), 1);
	if(qos == 2){
		retryPublisher.Send(retry);
		QCOMPARE(retryPublisher.Receive(), ack);
		QCOMPARE(sink.calls.load(), 1);
		retryPublisher.Send("6202002a");
		QCOMPARE(retryPublisher.Receive(), QByteArray("7002002a"));
	}
	QVERIFY(available.Receive(150).isEmpty());
	QVERIFY(resumed.Receive(150).isEmpty());
	const auto after = retained.GetRetainedMessages("a");
	QCOMPARE(after.size(), qsizetype(1));
	QCOMPARE(after.first().GetPayload(), QByteArray("y"));
}

void CMqttConformanceTest::RetainedReplayBackpressure()
{
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 10));
	retained.InitComponent();
	CMqttBrokerConfig config = TestConfig();
	config.maxQueuedMessages = 1;
	CMqttBroker broker(config);
	broker.SetRetainedStore(&retained);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	QVERIFY(broker.PublishMessage(CMqttMessage("a/1", "x", 1, true)));
	QVERIFY(broker.PublishMessage(CMqttMessage("a/2", "y", 1, true)));
	CMqttRawClient client;
	QVERIFY(client.Login(broker.GetListeningPort(), "73"));
	// An oversized replay must fail the filter, not silently lose a retained
	// message. A narrower filter in the same packet can still succeed.
	client.Send("820e00010003612f23010003612f3101");
	QCOMPARE(client.Receive(), QByteArray("900400018001"));
	const auto replay = client.Receive();
	QVERIFY(replay.startsWith("33080003612f31") && replay.endsWith("78"));
	client.Send("4002" + replay.mid(14, 4));
	client.Send("c000");
	QCOMPARE(client.Receive(), QByteArray("d000"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a/2", "z", 1)));
	QVERIFY(client.Receive(150).isEmpty());
	QVERIFY(broker.PublishMessage(CMqttMessage("a/1", "z", 1)));
	const auto delivery = client.Receive();
	QVERIFY(delivery.startsWith("32080003612f31") && delivery.endsWith("7a"));
}

// Block one publisher inside the application callback while a different worker
// accepts the same Client ID. The finite timeout also prevents a failed test
// assertion from indefinitely hanging broker teardown.
class CMqttBlockingSink: public IMqttMessageSink
{
public:
	mutable std::atomic<bool> entered{false};
	mutable QSemaphore resume;
	SinkResult ProcessMessage(const CMqttClientInfo&, const CMqttMessage& message) const override
	{
		if(message.GetPayload() == "x"){
			entered.store(true);
			if(!resume.tryAcquire(1, 10000)) return SR_FAILED;
		}
		return SR_ACCEPTED;
	}
};

void CMqttConformanceTest::TakeoverDuringSink_data()
{
	QTest::addColumn<QByteArray>("publication");
	QTest::addColumn<bool>("afterSink");
	QTest::newRow("qos0") << QByteArray("310400016178") << true;
	QTest::newRow("qos1-after") << QByteArray("3306000161002a78") << true;
	QTest::newRow("qos1-before") << QByteArray("3306000161002a78") << false;
	QTest::newRow("qos2-after") << QByteArray("3506000161002a78") << true;
	QTest::newRow("qos2-before") << QByteArray("3506000161002a78") << false;
}

void CMqttConformanceTest::TakeoverDuringSink()
{
	QFETCH(QByteArray, publication);
	QFETCH(bool, afterSink);
	CMqttBlockingSink sink;
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 100));
	retained.InitComponent();
	auto config = TestConfig();
	config.threadCount = 3;
	config.isAckAfterSink = afterSink;
	CMqttBroker broker(config);
	broker.SetMessageSink(&sink);
	broker.SetRetainedStore(&retained);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	// Release the sink even on a QTest early return, before broker destruction.
	struct ResumeOnExit { QSemaphore& sem; ~ResumeOnExit() { sem.release(); } } guard{sink.resume};
	CMqttRawClient subscriber, previous, replacement;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	subscriber.Send("8206000100016102");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000102"));
	QVERIFY(previous.Login(broker.GetListeningPort(), "70", false));
	previous.Send(publication);
	QTRY_VERIFY(sink.entered.load());
	QVERIFY(replacement.Login(broker.GetListeningPort(), "70", true));
	sink.resume.release();
	QTRY_COMPARE(previous.socket.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(retained.GetRetainedMessageCount(), 0);
	// The callback may have performed its own application side effect, but
	// the obsolete connection must not commit retained or subscriber state.
	subscriber.Send("c000");
	QCOMPARE(subscriber.Receive(), QByteArray("d000"));
	replacement.Send("300400016179");
	QCOMPARE(subscriber.Receive(), QByteArray("300400016179"));
}

void CMqttConformanceTest::KeepAliveDeadline()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	client.Send("100d00044d51545404020001000161");
	QCOMPARE(client.Receive(), QByteArray("20020000"));
	// Measure from immediately before the last valid control packet. The
	// server cannot have received it before this point. It must not close
	// before 1.5 times the negotiated one-second keep-alive interval.
	QElapsedTimer elapsed;
	elapsed.start();
	client.Send("c000");
	QCOMPARE(client.Receive(), QByteArray("d000"));
	QTRY_COMPARE_WITH_TIMEOUT(client.socket.state(), QAbstractSocket::UnconnectedState, 4000);
	QVERIFY2(elapsed.elapsed() >= 1500, "Keep-alive timer fired before the 1.5x deadline");
}

void CMqttConformanceTest::TopicByteIdentity()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient subscriber, publisher;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	QVERIFY(publisher.Login(broker.GetListeningPort(), "70"));
	// U+FEFF is part of the name; NFC and NFD strings remain distinct.
	subscriber.Send("820900010004efbbbf6100");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000100"));
	subscriber.Send("820700020002c3a900");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000200"));
	publisher.Send("300400016178");
	publisher.Send("3006000365cc8178");
	publisher.Send("c000");
	QCOMPARE(publisher.Receive(), QByteArray("d000"));
	subscriber.Send("c000");
	QCOMPARE(subscriber.Receive(), QByteArray("d000"));
	publisher.Send("30070004efbbbf6178");
	QCOMPARE(subscriber.Receive(), QByteArray("30070004efbbbf6178"));
	publisher.Send("30050002c3a979");
	QCOMPARE(subscriber.Receive(), QByteArray("30050002c3a979"));
}

void CMqttConformanceTest::RetainAndResubscribe()
{
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 100));
	retained.InitComponent();
	CMqttBroker broker(TestConfig());
	broker.SetRetainedStore(&retained);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient publisher, subscriber;
	QVERIFY(publisher.Login(broker.GetListeningPort(), "70"));
	publisher.Send("310400016178"); // retained x
	publisher.Send("300400016179"); // non-retained y must not overwrite x
	publisher.Send("e000");
	QTRY_VERIFY(!broker.IsClientConnected("p"));
	QCOMPARE(retained.GetRetainedMessageCount(), 1);
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	subscriber.Send("8206000100016100");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000100"));
	QCOMPARE(subscriber.Receive(), QByteArray("310400016178"));
	subscriber.Send("8206000200016102");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000202"));
	QCOMPARE(subscriber.Receive(), QByteArray("310400016178"));
	// Replacement filter takes effect: a QoS 2 live message is now QoS 2.
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "z", 2)));
	const auto live = subscriber.Receive();
	QVERIFY(live.startsWith("3406000161") && live.endsWith("7a"));
	const auto id = live.mid(10, 4);
	subscriber.Send("5002" + id);
	QCOMPARE(subscriber.Receive(), QByteArray("6202") + id);
	subscriber.Send("7002" + id);
}

void CMqttConformanceTest::UnsubscribeWithInflight()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient subscriber;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73", false));
	subscriber.Send("820a00010001610100016201");
	QCOMPARE(subscriber.Receive(), QByteArray("900400010101"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "x", 1)));
	const auto live = subscriber.Receive();
	QVERIFY(live.startsWith("3206000161") && live.endsWith("78"));
	const auto id = live.mid(10, 4);
	subscriber.Send("a2080002000161000162");
	QCOMPARE(subscriber.Receive(), QByteArray("b0020002"));
	subscriber.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("s"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "y", 1)));
	QVERIFY(broker.PublishMessage(CMqttMessage("b", "z", 1)));
	CMqttRawClient resumed;
	QVERIFY(resumed.Login(broker.GetListeningPort(), "73", false, true));
	QCOMPARE(resumed.Receive(), QByteArray("3a06000161") + id + "78");
	resumed.Send("4002" + id);
	resumed.Send("c000");
	QCOMPARE(resumed.Receive(), QByteArray("d000"));
}

void CMqttConformanceTest::Qos1IdentifierReuse()
{
	CMqttCountingSink sink;
	CMqttBroker broker(TestConfig());
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient publisher, subscriber;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	subscriber.Send("8206000100016100");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000100"));
	QVERIFY(publisher.Login(broker.GetListeningPort(), "70", false));
	publisher.Send("3206000161002a78");
	QCOMPARE(publisher.Receive(), QByteArray("4002002a"));
	QCOMPARE(subscriber.Receive(), QByteArray("300400016178"));
	// The same ID with DUP after PUBACK is a new inbound publication. The
	// outgoing QoS0 message must not inherit the incoming DUP flag.
	publisher.Send("3a06000161002a79");
	QCOMPARE(publisher.Receive(), QByteArray("4002002a"));
	QCOMPARE(subscriber.Receive(), QByteArray("300400016179"));
	QCOMPARE(sink.calls.load(), 2);
}

void CMqttConformanceTest::RejectedConnectPipeline()
{
	CMqttCountingSink sink;
	auto config = TestConfig();
	config.isAnonymousAllowed = false;
	CMqttBroker broker(config);
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	// CONNECT, PUBLISH and PINGREQ in one TCP write: no post-CONNECT traffic
	// may be processed when anonymous CONNECT is rejected.
	client.Send("100d00044d51545404020000000161300400016178c000");
	QCOMPARE(client.Receive(), QByteArray("20020005"));
	QVERIFY(client.Receive().isEmpty());
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(sink.calls.load(), 0);
	QCOMPARE(broker.GetSessionCount(), 0);
}

void CMqttConformanceTest::ClientIdBoundaries()
{
	auto config = TestConfig();
	config.maxClientIdLength = 23;
	CMqttBroker broker(config);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	const auto port = broker.GetListeningPort();
	// ASCII alphanumeric IDs, including the minimum and mandatory maximum.
	CMqttRawClient shortId, longId;
	QVERIFY(shortId.Login(port, QByteArray("A").toHex()));
	QVERIFY(longId.Login(port, QByteArray("0123456789abcdefghijkLM").toHex()));
	QCOMPARE(broker.GetConnectionCount(), 2);
	CMqttRawClient rejected;
	QVERIFY(rejected.Connect(port));
	const QByteArray tooLong = "0123456789abcdefghijkLMN";
	QCOMPARE(tooLong.size(), qsizetype(24));
	QByteArray frame = QByteArray::fromHex("100000044d515454040200000000");
	frame[1] = char(12 + tooLong.size());
	frame[13] = char(tooLong.size());
	frame += tooLong;
	rejected.Send(frame.toHex());
	QCOMPARE(rejected.Receive(), QByteArray("20020002"));
	QTRY_COMPARE(rejected.socket.state(), QAbstractSocket::UnconnectedState);
	CMqttRawClient generated1, generated2;
	QVERIFY(generated1.Login(port, QByteArray()));
	QVERIFY(generated2.Login(port, QByteArray()));
	QCOMPARE(broker.GetConnectionCount(), 4);
	QSet<QByteArray> ids;
	for(const auto& info : broker.GetConnectedClients()) ids.insert(info.GetClientId());
	QCOMPARE(ids.size(), qsizetype(4));
	QVERIFY(!ids.contains(QByteArray()));
}

void CMqttConformanceTest::GracefulWillDiscard()
{
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 100));
	retained.InitComponent();
	CMqttBroker broker(TestConfig());
	broker.SetRetainedStore(&retained);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient subscriber, publisher;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	subscriber.Send("8206000100016100");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000100"));
	QVERIFY(publisher.Connect(broker.GetListeningPort()));
	publisher.Send("101300044d51545404260000000163000161000178");
	QCOMPARE(publisher.Receive(), QByteArray("20020000"));
	publisher.Send("e000");
	QTRY_VERIFY(!broker.IsClientConnected("c"));
	QCOMPARE(retained.GetRetainedMessageCount(), 0);
	// A connection without a Will cannot produce one on network failure either.
	CMqttRawClient noWill;
	QVERIFY(noWill.Login(broker.GetListeningPort(), "64"));
	noWill.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("d"));
	subscriber.Send("c000");
	QCOMPARE(subscriber.Receive(), QByteArray("d000"));
	QCOMPARE(retained.GetRetainedMessageCount(), 0);
}

// Raw frame helpers deliberately do not call production MQTT wire code.
static QByteArray RawFrame(quint8 type, const QByteArray& body)
{
	QByteArray frame(1, char(type));
	qsizetype length = body.size();
	do{
		quint8 digit = static_cast<quint8>(length % 128);
		length /= 128;
		if(length) digit |= 0x80;
		frame.append(char(digit));
	} while(length);
	return frame + body;
}

static QByteArray RawField(const QByteArray& value)
{
	Q_ASSERT(value.size() <= 65535);
	QByteArray field;
	field.append(char((value.size() >> 8) & 0xff));
	field.append(char(value.size() & 0xff));
	return field + value;
}

static QByteArray RawConnectBody(int flags, const QByteArray& id = "a", const QByteArray& topic = "w",
		const QByteArray& user = "u", const QByteArray& password = QByteArray::fromHex("00ff"))
{
	QByteArray body = QByteArray::fromHex("00044d51545404000000");
	body[7] = char(flags);
	body += RawField(id);
	if(flags & 4) body += RawField(topic) + RawField(QByteArray::fromHex("00ff"));
	if(flags & 128) body += RawField(user);
	if(flags & 64) body += RawField(password);
	return body;
}

void CMqttConformanceTest::ConnectFlagMatrix_data()
{
	QTest::addColumn<int>("flags");
	QTest::addColumn<bool>("valid");
	for(int flags = 0; flags <= 255; ++flags){
		const bool hasWill = (flags & 4) != 0;
		const int willQos = (flags >> 3) & 3;
		const bool valid = !(flags & 1) && willQos != 3 &&
			(hasWill || !(flags & 0x38)) && (!(flags & 64) || (flags & 128));
		const QByteArray row = QByteArray::number(flags, 16);
		QTest::newRow(row.constData()) << flags << valid;
	}
}

void CMqttConformanceTest::ConnectFlagMatrix()
{
	QFETCH(int, flags);
	QFETCH(bool, valid);
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	client.Send(RawFrame(0x10, RawConnectBody(flags)).toHex());
	if(valid){
		QCOMPARE(client.Receive(), QByteArray("20020000"));
		client.Send("e000");
	}
	else QVERIFY(client.Receive().isEmpty());
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
}

void CMqttConformanceTest::ConnectFieldTruncation_data()
{
	QTest::addColumn<QByteArray>("body");
	const QByteArray complete = RawConnectBody(0xc6);
	// Keep the full protocol name/level, but truncate each subsequent byte.
	// Remaining Length describes the truncated body, so this is not a framer timeout.
	for(qsizetype size = 7; size < complete.size(); ++size){
		const QByteArray row = QByteArray::number(size);
		QTest::newRow(row.constData()) << complete.left(size);
	}
}

void CMqttConformanceTest::ConnectFieldTruncation()
{
	QFETCH(QByteArray, body);
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	client.Send(RawFrame(0x10, body).toHex());
	QVERIFY(client.Receive().isEmpty());
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
}

void CMqttConformanceTest::InvalidUtf8Fields_data()
{
	QTest::addColumn<QByteArray>("frame");
	QTest::addColumn<bool>("connectPacket");
	const QList<QByteArray> invalid = {"00", "80", "c0af", "e08080", "eda080", "f4908080", "f5808080", "e282", "f09f92"};
	for(const auto& hex : invalid){
		const auto value = QByteArray::fromHex(hex);
		const QList<QByteArray> frames = {
			RawFrame(0x10, RawConnectBody(2, value)),
			RawFrame(0x10, RawConnectBody(6, "a", value)),
			RawFrame(0x10, RawConnectBody(0x82, "a", "w", value)),
			RawFrame(0x30, RawField(value)),
			RawFrame(0x82, QByteArray::fromHex("0001") + RawField(value) + QByteArray(1, char(0))),
			RawFrame(0xa2, QByteArray::fromHex("0001") + RawField(value))};
		for(qsizetype i = 0; i < frames.size(); ++i){
			const auto row = hex + "-" + QByteArray::number(i);
			QTest::newRow(row.constData()) << frames.at(i).toHex() << (i < 3);
		}
	}
}

void CMqttConformanceTest::InvalidUtf8Fields()
{
	QFETCH(QByteArray, frame);
	QFETCH(bool, connectPacket);
	CMqttCountingSink sink;
	CMqttBroker broker(TestConfig());
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient client;
	if(connectPacket) QVERIFY(client.Connect(broker.GetListeningPort()));
	else QVERIFY(client.Login(broker.GetListeningPort(), "61"));
	client.Send(frame);
	QVERIFY(client.Receive().isEmpty());
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(sink.calls.load(), 0);
}

void CMqttConformanceTest::MaximumTopicLength()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient subscriber, publisher;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	QVERIFY(publisher.Login(broker.GetListeningPort(), "70"));
	const QByteArray topic(65535, 'a');
	const auto field = RawField(topic);
	subscriber.Send(RawFrame(0x82, QByteArray::fromHex("0001") + field + QByteArray(1, char(0))).toHex());
	QCOMPARE(subscriber.Receive(), QByteArray("9003000100"));
	const auto publication = RawFrame(0x30, field + "x").toHex();
	publisher.Send(publication);
	QCOMPARE(subscriber.Receive(), publication);
	subscriber.Send(RawFrame(0xa2, QByteArray::fromHex("0002") + field).toHex());
	QCOMPARE(subscriber.Receive(), QByteArray("b0020002"));
	publisher.Send(publication);
	publisher.Send("c000");
	QCOMPARE(publisher.Receive(), QByteArray("d000"));
	QVERIFY(subscriber.Receive(150).isEmpty());
}

void CMqttConformanceTest::VolatileWillRetry_data()
{
	QTest::addColumn<bool>("takeover");
	QTest::newRow("network-loss") << false;
	QTest::newRow("client-id-takeover") << true;
}

void CMqttConformanceTest::VolatileWillRetry()
{
	QFETCH(bool, takeover);
	auto config = TestConfig();
	config.sessionExpirySec = 0; // no expiry or recovery timer can trigger the retry
	config.maxQueuedMessages = 1;
	config.maxInflightMessages = 1;
	CMqttBroker broker(config);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient subscriber, publisher, replacement;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73", false));
	subscriber.Send("8206000100016101");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000101"));
	subscriber.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("s"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "q", 1)));
	QVERIFY(publisher.Connect(broker.GetListeningPort()));
	publisher.Send(RawFrame(0x10, RawConnectBody(0x0e, "p", "a")).toHex());
	QCOMPARE(publisher.Receive(), QByteArray("20020000"));
	if(takeover) QVERIFY(replacement.Login(broker.GetListeningPort(), "70"));
	else publisher.socket.abort();
	QTRY_COMPARE(publisher.socket.state(), QAbstractSocket::UnconnectedState);
	if(!takeover) QTRY_VERIFY(!broker.IsClientConnected("p"));
	CMqttRawClient resumed;
	QVERIFY(resumed.Login(broker.GetListeningPort(), "73", false, true));
	const auto queued = resumed.Receive();
	QVERIFY(queued.startsWith("3206000161") && queued.endsWith("71"));
	resumed.Send("4002" + queued.mid(10, 4));
	const auto will = resumed.Receive(5000);
	QVERIFY(will.startsWith("3207000161") && will.endsWith("00ff"));
	resumed.Send("4002" + will.mid(10, 4));
	QVERIFY(resumed.Receive(1200).isEmpty());
}


void CMqttConformanceTest::WillAdmissionLimit()
{
	auto config = TestConfig();
	config.maxConnections = 2;
	config.sessionExpirySec = 0;
	CMqttCountingSink sink;
	sink.fail = true;
	CMqttBroker broker(config);
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	const auto port = broker.GetListeningPort();
	const auto willConnect = [](const QByteArray& id){
		return RawFrame(0x10, RawConnectBody(0x0e, id, "a")).toHex();
	};
	CMqttRawClient first;
	QVERIFY(first.Connect(port));
	first.Send(willConnect("p"));
	QCOMPARE(first.Receive(), QByteArray("20020000"));
	first.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("p"));
	QTRY_VERIFY(sink.calls.load() >= 1);
	CMqttRawClient active;
	QVERIFY(active.Connect(port));
	active.Send(willConnect("q"));
	QCOMPARE(active.Receive(), QByteArray("20020000"));
	// Both Will slots are occupied, although only one transport is open.
	CMqttRawClient rejected;
	QVERIFY(rejected.Connect(port));
	rejected.Send(willConnect("q"));
	QCOMPARE(rejected.Receive(), QByteArray("20020003"));
	QTRY_COMPARE(rejected.socket.state(), QAbstractSocket::UnconnectedState);
	active.Send("c000");
	QCOMPARE(active.Receive(), QByteArray("d000")); // rejected takeover leaves original alive
	active.Send("e000"); // releases its slot without publishing
	QTRY_COMPARE(active.socket.state(), QAbstractSocket::UnconnectedState);
	CMqttRawClient next;
	QVERIFY(next.Connect(port));
	next.Send(willConnect("r"));
	QCOMPARE(next.Receive(), QByteArray("20020000"));
	next.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("r"));
	CMqttRawClient subscriber;
	QVERIFY(subscriber.Login(port, "73")); // no Will: still admissible while saturated
	subscriber.Send("8206000100016101");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000101"));
	sink.fail = false;
	QSet<QByteArray> ids;
	for(int i = 0; i < 2; ++i){
		const auto message = subscriber.Receive(5000);
		QVERIFY(message.startsWith("3207000161") && message.endsWith("00ff"));
		const auto id = message.mid(10, 4);
		QVERIFY(!ids.contains(id));
		ids.insert(id);
		subscriber.Send("4002" + id);
	}
	QVERIFY(subscriber.Receive(1200).isEmpty());
	CMqttRawClient accepted;
	QVERIFY(accepted.Connect(port));
	accepted.Send(willConnect("s"));
	QCOMPARE(accepted.Receive(), QByteArray("20020000"));
	accepted.Send("e000");
}

void CMqttConformanceTest::WillRetrySurvivesRestart()
{
	auto config = TestConfig();
	config.maxConnections = 1;
	config.sessionExpirySec = 0;
	CMqttCountingSink sink;
	sink.fail = true;
	CMqttBroker broker(config);
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient first;
	QVERIFY(first.Connect(broker.GetListeningPort()));
	first.Send(RawFrame(0x10, RawConnectBody(0x0e, "p", "a")).toHex());
	QCOMPARE(first.Receive(), QByteArray("20020000"));
	first.socket.abort();
	QTRY_VERIFY(sink.calls.load() >= 1);
	broker.Stop();
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient rejected;
	QVERIFY(rejected.Connect(broker.GetListeningPort()));
	rejected.Send(RawFrame(0x10, RawConnectBody(0x0e, "q", "a")).toHex());
	QCOMPARE(rejected.Receive(), QByteArray("20020003"));
	QTRY_COMPARE(rejected.socket.state(), QAbstractSocket::UnconnectedState);
	CMqttRawClient subscriber;
	QVERIFY(subscriber.Login(broker.GetListeningPort(), "73"));
	subscriber.Send("8206000100016101");
	QCOMPARE(subscriber.Receive(), QByteArray("9003000101"));
	sink.fail = false;
	const auto message = subscriber.Receive(5000);
	QVERIFY(message.startsWith("3207000161") && message.endsWith("00ff"));
	subscriber.Send("4002" + message.mid(10, 4));
	QVERIFY(subscriber.Receive(1200).isEmpty());
}

void CMqttConformanceTest::MixedQosReconnectOrder()
{
	CMqttBroker broker(TestConfig());
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient sub;
	QVERIFY(sub.Login(broker.GetListeningPort(), "73", false));
	sub.Send("8206000100016102");
	QCOMPARE(sub.Receive(), QByteArray("9003000102"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "x", 1)));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "y", 2)));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "z", 2)));
	const auto first = sub.Receive(), second = sub.Receive(), third = sub.Receive();
	QVERIFY(first.startsWith("3206000161") && first.endsWith("78"));
	QVERIFY(second.startsWith("3406000161") && second.endsWith("79"));
	QVERIFY(third.startsWith("3406000161") && third.endsWith("7a"));
	const auto secondId = second.mid(10, 4), thirdId = third.mid(10, 4);
	// A PUBREC transitions the second publication; leave its PUBREL outstanding.
	sub.Send("5002" + secondId);
	QCOMPARE(sub.Receive(), QByteArray("6202") + secondId);
	sub.socket.abort();
	QTRY_VERIFY(!broker.IsClientConnected("s"));
	CMqttRawClient resumed;
	QVERIFY(resumed.Login(broker.GetListeningPort(), "73", false, true));
	QCOMPARE(resumed.Receive(), QByteArray("3a") + first.mid(2));
	QCOMPARE(resumed.Receive(), QByteArray("3c") + third.mid(2));
	QCOMPARE(resumed.Receive(), QByteArray("6202") + secondId);
	resumed.Send("4002" + first.mid(10, 4));
	resumed.Send("5002" + thirdId);
	QCOMPARE(resumed.Receive(), QByteArray("6202") + thirdId);
	resumed.Send("7002" + secondId);
	resumed.Send("7002" + thirdId);
	resumed.Send("c000");
	QCOMPARE(resumed.Receive(), QByteArray("d000"));
	QVERIFY(resumed.Receive(150).isEmpty());
}

void CMqttConformanceTest::ConcurrentRetainedResubscribe()
{
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 10));
	retained.InitComponent();
	CMqttBroker broker(TestConfig());
	broker.SetRetainedStore(&retained);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CMqttRawClient sub, pub;
	QVERIFY(sub.Login(broker.GetListeningPort(), "73"));
	QVERIFY(pub.Login(broker.GetListeningPort(), "70"));
	QVERIFY(broker.PublishMessage(CMqttMessage("a", "x", 0, true)));
	sub.Send("8206000100016100");
	QCOMPARE(sub.Receive(), QByteArray("9003000100"));
	QCOMPARE(sub.Receive(), QByteArray("310400016178"));
	// Race a retained update on another worker with a repeated subscription.
	// The registry lock linearizes the update and retained replay. The live
	// publication is always RETAIN=0, and the replay always RETAIN=1.
	sub.Send("8206000200016100");
	pub.Send("310400016179");
	pub.Send("c000");
	QCOMPARE(pub.Receive(), QByteArray("d000"));
	QList<QByteArray> frames;
	for(int i = 0; i < 3; ++i) frames.append(sub.Receive());
	QCOMPARE(frames.count(QByteArray("9003000200")), 1);
	QCOMPARE(frames.count(QByteArray("300400016179")), 1);
	const auto replayOld = frames.indexOf(QByteArray("310400016178"));
	const auto replayNew = frames.indexOf(QByteArray("310400016179"));
	QVERIFY((replayOld >= 0) != (replayNew >= 0));
	const auto replay = qMax(replayOld, replayNew);
	QVERIFY(frames.indexOf(QByteArray("9003000200")) < replay);
	if(replayOld >= 0) QVERIFY(replayOld < frames.indexOf(QByteArray("300400016179")));
	QVERIFY(sub.Receive(150).isEmpty());
}

I_ADD_TEST(CMqttConformanceTest);
