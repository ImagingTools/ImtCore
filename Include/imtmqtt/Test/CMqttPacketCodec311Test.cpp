// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttPacketCodec311Test.h"
#include <imtmqtt/CMqttPacketCodec311.h>
#include <imtmqtt/CMqttAckPacket.h>
#include <imtmqtt/CMqttConnectPacket.h>
#include <imtmqtt/CMqttConnackPacket.h>
#include <imtmqtt/CMqttPublishPacket.h>
#include <imtmqtt/CMqttSubscribePacket.h>
#include <imtmqtt/CMqttSubackPacket.h>
#include <imtmqtt/CMqttUnsubscribePacket.h>

using namespace imtmqtt;

void CMqttPacketCodec311Test::KnownPacketsTest()
{
	CMqttPacketCodec311 codec;
	QString error;
	CMqttConnectPacket connect;
	connect.SetClientId("a");
	QCOMPARE(codec.EncodePacket(connect), QByteArray::fromHex("100d00044d51545404020000000161"));
	const QList<QByteArray> frames = {
		"20020000", "40020001", "50020001", "62020001", "70020001",
		"b0020001", "c000", "d000", "e000"
	};
	for(const auto& hex : frames){
		const auto frame = QByteArray::fromHex(hex);
		auto packet = codec.DecodePacket(frame, error);
		QVERIFY2(packet != nullptr, qPrintable(error));
		QCOMPARE(codec.EncodePacket(*packet), frame);
	}
}

void CMqttPacketCodec311Test::ConnectTest()
{
	CMqttPacketCodec311 codec;
	for(int will = 0; will < 2; ++will){
		for(int credentials = 0; credentials < 3; ++credentials){
			CMqttConnectPacket sent;
			sent.SetClientId("test-client");
			sent.SetCleanSession(false);
			sent.SetKeepAliveSec(65535);
			if(will){
				sent.SetWill(CMqttMessage("will/topic", QByteArray::fromHex("00ff"), 2, true));
			}
			if(credentials >= 1){ sent.SetUserName("user"); }
			if(credentials == 2){ sent.SetPassword(QByteArray::fromHex("00ff")); }
			QString error;
			const auto frame = codec.EncodePacket(sent);
			auto packet = codec.DecodePacket(frame, error);
			const auto* p = dynamic_cast<const CMqttConnectPacket*>(packet.get());
			QVERIFY2(p != nullptr, qPrintable(error));
			QCOMPARE(p->GetClientId(), sent.GetClientId());
			QCOMPARE(p->GetKeepAliveSec(), sent.GetKeepAliveSec());
			QCOMPARE(p->IsCleanSession(), sent.IsCleanSession());
			QCOMPARE(p->HasWill(), sent.HasWill());
			QCOMPARE(p->HasUserName(), sent.HasUserName());
			QCOMPARE(p->HasPassword(), sent.HasPassword());
			QCOMPARE(p->GetUserName(), sent.GetUserName());
			QCOMPARE(p->GetPassword(), sent.GetPassword());
			if(will){ QVERIFY(p->GetWill() == sent.GetWill()); }
			QCOMPARE(codec.EncodePacket(*p), frame);
		}
	}
}

void CMqttPacketCodec311Test::PublishTest()
{
	CMqttPacketCodec311 codec;
	for(int qos = 0; qos <= 2; ++qos){
		for(int size : {0, 1024 * 1024}){
			const CMqttMessage message("a/b", QByteArray(size, char(0xff)), qos, true);
			const CMqttPublishPacket sent(message, qos ? quint16(17) : quint16(0), qos != 0);
			QString error;
			const auto frame = codec.EncodePacket(sent);
			auto packet = codec.DecodePacket(frame, error);
			const auto* p = dynamic_cast<const CMqttPublishPacket*>(packet.get());
			QVERIFY2(p != nullptr, qPrintable(error));
			QVERIFY(p->GetApplicationMessage() == message);
			QCOMPARE(p->GetPacketId(), sent.GetPacketId());
			QCOMPARE(p->IsDuplicate(), sent.IsDuplicate());
			QCOMPARE(codec.EncodePacket(*p), frame);
		}
	}
	QCOMPARE(codec.EncodePacket(CMqttPublishPacket(CMqttMessage("a", ""))), QByteArray::fromHex("3003000161"));
}

void CMqttPacketCodec311Test::SubscriptionPacketsTest()
{
	CMqttPacketCodec311 codec;
	const CMqttSubscribePacket subscribe(1, {{"a/+", 1}, {"b/#", 2}});
	const CMqttSubackPacket suback(1, {0, 1, 2, 0x80});
	const CMqttUnsubscribePacket unsubscribe(1, {"a/+", "b/#"});
	QString error;
	for(const CMqttPacket* sent : {static_cast<const CMqttPacket*>(&subscribe), static_cast<const CMqttPacket*>(&suback), static_cast<const CMqttPacket*>(&unsubscribe)}){
		const auto frame = codec.EncodePacket(*sent);
		auto packet = codec.DecodePacket(frame, error);
		QVERIFY2(packet != nullptr, qPrintable(error));
		QCOMPARE(codec.EncodePacket(*packet), frame);
	}
}

void CMqttPacketCodec311Test::MalformedTest_data()
{
	QTest::addColumn<QByteArray>("frame");
	QTest::newRow("type zero") << QByteArray::fromHex("0000");
	QTest::newRow("reserved type") << QByteArray::fromHex("f000");
	QTest::newRow("qos3") << QByteArray::fromHex("36050001610001");
	QTest::newRow("qos0 dup") << QByteArray::fromHex("3803000161");
	QTest::newRow("wildcard topic") << QByteArray::fromHex("300300012b");
	QTest::newRow("zero id") << QByteArray::fromHex("32050001610000");
	QTest::newRow("pubrel flags") << QByteArray::fromHex("60020001");
	QTest::newRow("empty subscribe") << QByteArray::fromHex("82020001");
	QTest::newRow("subscribe qos3") << QByteArray::fromHex("8206000100016103");
	QTest::newRow("empty unsubscribe") << QByteArray::fromHex("a2020001");
	QTest::newRow("connack flags") << QByteArray::fromHex("20020200");
	QTest::newRow("connack rejected session") << QByteArray::fromHex("20020105");
	QTest::newRow("invalid suback") << QByteArray::fromHex("9003000103");
	QTest::newRow("connect reserved flag") << QByteArray::fromHex("100d00044d51545404030000000161");
	QTest::newRow("password without username") << QByteArray::fromHex("100d00044d51545404420000000161");
	QTest::newRow("invalid utf8") << QByteArray::fromHex("100d00044d515454040200000001ff");
	QTest::newRow("extra bytes") << QByteArray::fromHex("c00000");
	QTest::newRow("short frame") << QByteArray::fromHex("c001");
	QTest::newRow("ping flags") << QByteArray::fromHex("c100");
}

void CMqttPacketCodec311Test::MalformedTest()
{
	QFETCH(QByteArray, frame);
	CMqttPacketCodec311 codec;
	QString error;
	QVERIFY(!codec.DecodePacket(frame, error));
	QVERIFY(!error.isEmpty());
}

void CMqttPacketCodec311Test::UnsupportedLevelTest()
{
	CMqttPacketCodec311 codec;
	QString error;
	auto packet = codec.DecodePacket(QByteArray::fromHex("100700044d51545405"), error);
	const auto* connect = dynamic_cast<const CMqttConnectPacket*>(packet.get());
	QVERIFY(connect != nullptr);
	QCOMPARE(connect->GetProtocolLevel(), 5);
}

void CMqttPacketCodec311Test::EncodeInvalidTest()
{
	CMqttPacketCodec311 codec;
	CMqttConnectPacket connect;
	connect.SetClientId(QByteArray(65536, 'a'));
	QVERIFY(codec.EncodePacket(connect).isEmpty());
	QVERIFY(codec.EncodePacket(CMqttPublishPacket(CMqttMessage("a/#", "bad"))).isEmpty());
	QVERIFY(codec.EncodePacket(CMqttAckPacket(CMqttPacket::PT_PUBACK, 0)).isEmpty());
}

I_ADD_TEST(CMqttPacketCodec311Test);
