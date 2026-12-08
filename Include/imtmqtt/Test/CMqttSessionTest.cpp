// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttSessionTest.h"
#include <imtmqtt/CMqttSession.h>
#include <atomic>
#include <QtCore/QElapsedTimer>
#include <thread>
#include <vector>

using namespace imtmqtt;

void CMqttSessionTest::OfflineQueueTest()
{
	CMqttSession session("client", false, 1, 2);
	QVERIFY(!session.IsOnline());
	QCOMPARE(session.EnqueueMessage(CMqttMessage("a", "0", 0)), CMqttSession::ER_DROPPED_OFFLINE);
	QCOMPARE(session.EnqueueMessage(CMqttMessage("a", "1", 1)), CMqttSession::ER_QUEUED);
	QCOMPARE(session.EnqueueMessage(CMqttMessage("a", "2", 2)), CMqttSession::ER_QUEUED);
	QCOMPARE(session.EnqueueMessage(CMqttMessage("a", "3", 1)), CMqttSession::ER_DROPPED_QUEUE_FULL);
	QVERIFY(session.TakeMessagesToSend().isEmpty());
	session.SetOnline(true);
	QCOMPARE(session.GetOfflineSinceMs(), qint64(0));
	const auto taken = session.TakeMessagesToSend();
	QCOMPARE(taken.size(), qsizetype(1));
	QVERIFY(taken.first().packetId != 0);
	QCOMPARE(taken.first().message.GetPayload(), QByteArray("1"));
	QVERIFY(session.TakeMessagesToSend().isEmpty());
	QVERIFY(session.AcknowledgePuback(taken.first().packetId));
	QCOMPARE(session.TakeMessagesToSend().size(), qsizetype(1));
	session.SetOnline(false);
	QVERIFY(session.GetOfflineSinceMs() > 0);
}

void CMqttSessionTest::QosFlowTest()
{
	CMqttSession session("client", false, 2, 10);
	session.SetOnline(true);
	session.EnqueueMessage(CMqttMessage("a", "1", 1));
	session.EnqueueMessage(CMqttMessage("a", "2", 2));
	session.EnqueueMessage(CMqttMessage("a", "3", 1));
	session.EnqueueMessage(CMqttMessage("a", "4", 0));
	const auto initial = session.TakeMessagesToSend();
	QCOMPARE(initial.size(), qsizetype(2));
	QVERIFY(session.TakeMessagesToSend().isEmpty());
	const auto resend = session.GetMessagesToResend();
	QCOMPARE(resend.size(), qsizetype(2));
	QCOMPARE(resend.at(0).packetId, initial.at(0).packetId);
	QVERIFY(resend.at(0).isDuplicate && resend.at(1).isDuplicate);
	const auto secondId = initial.at(1).packetId;
	QVERIFY(!session.AcknowledgePubcomp(secondId));
	QVERIFY(session.AcknowledgePubrec(secondId));
	QVERIFY(session.AcknowledgePubrec(secondId));
	QCOMPARE(session.GetPacketIdsToRelease(), QList<quint16>{secondId});
	QVERIFY(!session.AcknowledgePuback(secondId));
	QVERIFY(session.AcknowledgePuback(initial.at(0).packetId));
	const auto more = session.TakeMessagesToSend();
	QCOMPARE(more.size(), qsizetype(2));
	QCOMPARE(more.at(0).message.GetPayload(), QByteArray("3"));
	QCOMPARE(more.at(1).packetId, quint16(0));
	QVERIFY(session.AcknowledgePubcomp(secondId));
	QVERIFY(!session.AcknowledgePubcomp(secondId));
}

void CMqttSessionTest::PacketIdentifierTest()
{
	CMqttSession session("client", false, 65536, 65536);
	session.SetOnline(true);
	for(int i = 0; i < 65536; ++i){
		QCOMPARE(session.EnqueueMessage(CMqttMessage("a", "x", 1)), CMqttSession::ER_QUEUED);
	}
	const auto batch = session.TakeMessagesToSend();
	QCOMPARE(batch.size(), qsizetype(65535));
	QSet<quint16> ids;
	for(const auto& message : batch){
		QVERIFY(message.packetId != 0);
		QVERIFY(!ids.contains(message.packetId));
		ids.insert(message.packetId);
	}
	QCOMPARE(session.GetQueuedMessageCount(), 1);
	QVERIFY(session.AcknowledgePuback(batch.first().packetId));
	const auto next = session.TakeMessagesToSend();
	QCOMPARE(next.size(), qsizetype(1));
	QCOMPARE(next.first().packetId, batch.first().packetId);
}

void CMqttSessionTest::IncomingQos2Test()
{
	CMqttSession session("client", false, 2, 10);
	QVERIFY(session.RegisterIncomingQos2(1));
	QVERIFY(!session.RegisterIncomingQos2(1));
	QVERIFY(session.ReleaseIncomingQos2(1));
	QVERIFY(!session.ReleaseIncomingQos2(1));
	QVERIFY(session.RegisterIncomingQos2(1));
}

void CMqttSessionTest::ClearMessagesTest()
{
	CMqttSession session("client", false, 2, 10);
	session.SetSubscription("a/#", 1);
	session.SetWill(CMqttMessage("will", "data", 1));
	session.EnqueueMessage(CMqttMessage("a", "x", 1));
	session.RegisterIncomingQos2(1);
	session.ClearMessages();
	QCOMPARE(session.GetQueuedMessageCount(), 0);
	QVERIFY(!session.ReleaseIncomingQos2(1));
	QVERIFY(session.HasWill());
	QCOMPARE(session.GetSubscriptions().value("a/#"), 1);
}

void CMqttSessionTest::ConcurrentQueueTest()
{
	CMqttSession session("client", false, 32, 4000);
	session.SetOnline(true);
	std::atomic<int> done{0};
	std::atomic<bool> ok{true};
	std::vector<std::thread> writers;
	for(int worker = 0; worker < 4; ++worker){
		writers.emplace_back([&, worker](){
			for(int i = 0; i < 1000; ++i){
				if(session.EnqueueMessage(CMqttMessage("a", QByteArray::number(worker * 1000 + i), 1)) != CMqttSession::ER_QUEUED) ok = false;
			}
			++done;
		});
	}
	QSet<QByteArray> received;
	QElapsedTimer deadline;
	deadline.start();
	while((done.load() < 4 || session.GetQueuedMessageCount() > 0) && deadline.elapsed() < 10000){
		for(const auto& item : session.TakeMessagesToSend()){
			if(received.contains(item.message.GetPayload()) || !session.AcknowledgePuback(item.packetId)) ok = false;
			received.insert(item.message.GetPayload());
		}
		std::this_thread::yield();
	}
	for(auto& worker : writers) worker.join();
	QVERIFY(ok.load());
	QCOMPARE(received.size(), qsizetype(4000));
	QCOMPARE(session.GetInflightMessageCount(), 0);
}

I_ADD_TEST(CMqttSessionTest);
