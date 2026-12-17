// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttPacketTest.h"


// ImtCore includes
#include <imtmqtt/CMqttAckPacket.h>
#include <imtmqtt/CMqttConnackPacket.h>
#include <imtmqtt/CMqttConnectPacket.h>
#include <imtmqtt/CMqttPublishPacket.h>
#include <imtmqtt/CMqttSubackPacket.h>
#include <imtmqtt/CMqttSubscribePacket.h>
#include <imtmqtt/CMqttUnsubscribePacket.h>


using namespace imtmqtt;


// private slots

void CMqttPacketTest::PacketTypesTest()
{
	QCOMPARE(CMqttConnectPacket().GetPacketType(), CMqttPacket::PT_CONNECT);
	QCOMPARE(CMqttConnackPacket().GetPacketType(), CMqttPacket::PT_CONNACK);
	QCOMPARE(CMqttPublishPacket().GetPacketType(), CMqttPacket::PT_PUBLISH);
	QCOMPARE(CMqttAckPacket(CMqttPacket::PT_PUBREL, 5).GetPacketType(), CMqttPacket::PT_PUBREL);
	QCOMPARE(CMqttSubscribePacket().GetPacketType(), CMqttPacket::PT_SUBSCRIBE);
	QCOMPARE(CMqttSubackPacket().GetPacketType(), CMqttPacket::PT_SUBACK);
	QCOMPARE(CMqttUnsubscribePacket().GetPacketType(), CMqttPacket::PT_UNSUBSCRIBE);
	QCOMPARE(CMqttPacket(CMqttPacket::PT_PINGREQ).GetPacketType(), CMqttPacket::PT_PINGREQ);

	// The values are the packet types of the fixed header.
	QCOMPARE(static_cast<int>(CMqttPacket::PT_CONNECT), 1);
	QCOMPARE(static_cast<int>(CMqttPacket::PT_DISCONNECT), 14);
}


void CMqttPacketTest::ConnectDefaultsTest()
{
	const CMqttConnectPacket packet;

	QCOMPARE(packet.GetProtocolName(), QByteArrayLiteral("MQTT"));
	QCOMPARE(packet.GetProtocolLevel(), static_cast<int>(CMqttPacket::PL_MQTT_311));
	QVERIFY(packet.IsCleanSession());
	QCOMPARE(packet.GetKeepAliveSec(), 0);
	QVERIFY(packet.GetClientId().isEmpty());
	QVERIFY(!packet.HasWill());
	QVERIFY(!packet.HasUserName());
	QVERIFY(!packet.HasPassword());
}


void CMqttPacketTest::ConnectOptionalFieldsTest()
{
	CMqttConnectPacket packet;

	// An empty user name and an empty password are values, not their absence.
	packet.SetUserName(QByteArray());
	packet.SetPassword(QByteArray());
	QVERIFY(packet.HasUserName());
	QVERIFY(packet.HasPassword());

	packet.ClearUserName();
	packet.ClearPassword();
	QVERIFY(!packet.HasUserName());
	QVERIFY(!packet.HasPassword());

	const CMqttMessage will(QByteArrayLiteral("devices/1/state"), QByteArrayLiteral("offline"), 1, true);
	packet.SetWill(will);
	QVERIFY(packet.HasWill());
	QCOMPARE(packet.GetWill(), will);

	packet.ClearWill();
	QVERIFY(!packet.HasWill());
	QCOMPARE(packet.GetWill(), CMqttMessage());
}


void CMqttPacketTest::PublishTest()
{
	const CMqttMessage message(QByteArrayLiteral("a/b"), QByteArrayLiteral("payload"), 2, true);
	const CMqttPublishPacket packet(message, 10, true);

	QCOMPARE(packet.GetApplicationMessage(), message);
	QCOMPARE(packet.GetPacketId(), quint16(10));
	QVERIFY(packet.IsDuplicate());

	const CMqttPublishPacket defaultPacket;
	QCOMPARE(defaultPacket.GetPacketId(), quint16(0));
	QVERIFY(!defaultPacket.IsDuplicate());
	QCOMPARE(defaultPacket.GetApplicationMessage().GetQos(), 0);
}


void CMqttPacketTest::MessageEqualityTest()
{
	const CMqttMessage message(QByteArrayLiteral("a"), QByteArrayLiteral("1"), 1, false);

	QVERIFY(message == CMqttMessage(QByteArrayLiteral("a"), QByteArrayLiteral("1"), 1, false));
	QVERIFY(message != CMqttMessage(QByteArrayLiteral("b"), QByteArrayLiteral("1"), 1, false));
	QVERIFY(message != CMqttMessage(QByteArrayLiteral("a"), QByteArrayLiteral("2"), 1, false));
	QVERIFY(message != CMqttMessage(QByteArrayLiteral("a"), QByteArrayLiteral("1"), 0, false));
	QVERIFY(message != CMqttMessage(QByteArrayLiteral("a"), QByteArrayLiteral("1"), 1, true));
}


void CMqttPacketTest::SubscribeTest()
{
	CMqttSubscribePacket::SubscriptionList subscriptions;
	subscriptions.append({QByteArrayLiteral("a/#"), 1});
	subscriptions.append({QByteArrayLiteral("b/+"), 2});

	const CMqttSubscribePacket packet(7, subscriptions);
	QCOMPARE(packet.GetPacketId(), quint16(7));
	QCOMPARE(packet.GetSubscriptions(), subscriptions);

	const CMqttSubackPacket suback(7, {1, CMqttSubackPacket::s_failureReturnCode});
	QCOMPARE(suback.GetReturnCodes(), QList<int>({1, 0x80}));
}


I_ADD_TEST(CMqttPacketTest);

