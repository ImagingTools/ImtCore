// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttStreamFramerTest.h"
#include <imtmqtt/CMqttStreamFramer.h>
#include <imtmqtt/CMqttWireTools.h>
#include <random>

using imtmqtt::CMqttStreamFramer;
using imtmqtt::CMqttWireTools;

void CMqttStreamFramerTest::FragmentationTest()
{
	QList<QByteArray> packets;
	QByteArray stream;
	for(int i = 0; i < 100; ++i){
		const QByteArray packet = QByteArray(1, char(0x30)) +
			CMqttWireTools::EncodeRemainingLength(i * 3) + QByteArray(i * 3, char(i));
		packets.append(packet);
		stream += packet;
	}
	for(int mode = 0; mode < 3; ++mode){
		CMqttStreamFramer framer(1024);
		std::mt19937 random(17);
		int offset = 0;
		int index = 0;
		while(offset < stream.size()){
			const int size = mode == 0 ? 1 : mode == 1 ? static_cast<int>(stream.size()) : 1 + static_cast<int>(random() % 137);
			const QByteArray chunk = stream.mid(offset, size);
			offset += static_cast<int>(chunk.size());
			framer.AppendData(chunk);
			QByteArray frame;
			auto status = framer.TakeFrame(frame);
			while(status == CMqttStreamFramer::FS_FRAME){
				QVERIFY(index < packets.size());
				QCOMPARE(frame, packets.at(index++));
				status = framer.TakeFrame(frame);
			}
			QCOMPARE(status, CMqttStreamFramer::FS_NEED_MORE);
		}
		QCOMPARE(index, 100);
		QCOMPARE(framer.GetBufferedSize(), 0);
	}
}

void CMqttStreamFramerTest::LimitTest()
{
	CMqttStreamFramer framer(5);
	QByteArray frame("unchanged");
	framer.AppendData(QByteArray::fromHex("3003"));
	QCOMPARE(framer.TakeFrame(frame), CMqttStreamFramer::FS_NEED_MORE);
	QCOMPARE(frame, QByteArray("unchanged"));
	framer.AppendData("abc");
	QCOMPARE(framer.TakeFrame(frame), CMqttStreamFramer::FS_FRAME);
	QCOMPARE(frame, QByteArray::fromHex("3003616263"));
	framer.AppendData(QByteArray::fromHex("3004"));
	QCOMPARE(framer.TakeFrame(frame), CMqttStreamFramer::FS_TOO_LARGE);
	QCOMPARE(framer.GetBufferedSize(), 2);
	framer.Reset();
	framer.AppendData(QByteArray::fromHex("3080808001"));
	QCOMPARE(framer.TakeFrame(frame), CMqttStreamFramer::FS_TOO_LARGE);
	QCOMPARE(framer.GetBufferedSize(), 5);
}

void CMqttStreamFramerTest::MalformedTest()
{
	CMqttStreamFramer framer(1024);
	QByteArray frame("unchanged");
	framer.AppendData(QByteArray::fromHex("30808080"));
	QCOMPARE(framer.TakeFrame(frame), CMqttStreamFramer::FS_NEED_MORE);
	framer.AppendData(QByteArray::fromHex("8001"));
	QCOMPARE(framer.TakeFrame(frame), CMqttStreamFramer::FS_MALFORMED);
	QCOMPARE(frame, QByteArray("unchanged"));
	QCOMPARE(framer.GetBufferedSize(), 6);
	QCOMPARE(framer.TakeFrame(frame), CMqttStreamFramer::FS_MALFORMED);
	framer.Reset();
	QCOMPARE(framer.GetBufferedSize(), 0);
}

void CMqttStreamFramerTest::ProtocolLevelTest()
{
	QCOMPARE(CMqttStreamFramer::GetConnectProtocolLevel(QByteArray::fromHex("100700044d51545404")), 4);
	QCOMPARE(CMqttStreamFramer::GetConnectProtocolLevel(QByteArray::fromHex("100700044d51545405")), 5);
	QCOMPARE(CMqttStreamFramer::GetConnectProtocolLevel(QByteArray::fromHex("100900064d514973647003")), 3);
	QCOMPARE(CMqttStreamFramer::GetConnectProtocolLevel(QByteArray::fromHex("c000")), -1);
	QCOMPARE(CMqttStreamFramer::GetConnectProtocolLevel(QByteArray::fromHex("100700044d515454")), -1);
	QCOMPARE(CMqttStreamFramer::GetConnectProtocolLevel(QByteArray::fromHex("100600044d515454")), -1);
}

I_ADD_TEST(CMqttStreamFramerTest);
