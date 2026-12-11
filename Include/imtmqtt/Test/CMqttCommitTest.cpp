// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttCommitTest.h"

#include <atomic>
#include <chrono>
#include <future>
#include <thread>
#include <vector>

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>
#include <QtCore/QSemaphore>
#include <QtCore/QUuid>
#include <QtNetwork/QTcpSocket>
#include <icomp/TSimComponentWrap.h>
#include <imtmqtt/CMqttBroker.h>
#include <imtmqtt/CMqttCommitSequencer.h>
#include <imtmqtt/CMqttConnectPacket.h>
#include <imtmqtt/CMqttPacketCodec311.h>
#include <imtmqtt/CMqttPostgresStoreComp.h>
#include <imtmqtt/CMqttPublishPacket.h>
#include <imtmqtt/CMqttStreamFramer.h>
#include <imtmqtt/CMqttSubscribePacket.h>

using namespace imtmqtt;

namespace
{

using Change = IMqttSessionStore::Change;

// Legacy session store whose group commit can be held in the middle of a write.
class CBlockingStore: public IMqttSessionStore
{
public:
	bool LoadSessions(QHash<QByteArray, QByteArray>& sessions) override
	{
		QMutexLocker lock(&mutex);
		sessions = saved;
		return true;
	}

	bool SaveSession(const QByteArray& id, const QByteArray& snapshot) override
	{
		QMutexLocker lock(&mutex);
		saved.insert(id, snapshot);
		return true;
	}

	bool RemoveSession(const QByteArray& id) override
	{
		QMutexLocker lock(&mutex);
		saved.remove(id);
		return true;
	}

	bool BeginIncomingEvent(const QByteArray&, quint16 packetId, const QByteArray&, QByteArray& eventId) override
	{
		if(packetId == 99) return false;
		eventId = QByteArray(16, char(packetId));
		return true;
	}

	bool CommitChanges(QList<Change>& changes) override
	{
		{
			QMutexLocker lock(&mutex);
			batches.append(int(changes.size()));
			for(const auto& change : changes){
				if(change.kind == Change::CK_SESSIONS && !change.sessions.isEmpty()) order.append(change.sessions.cbegin().key());
			}
		}
		entered.release();
		if(isBlocking) release.acquire();
		if(failNext.exchange(false)) return false;
		return IMqttSessionStore::CommitChanges(changes);
	}

	void Drain()
	{
		entered.tryAcquire(entered.available());
	}

	QMutex mutex;
	QHash<QByteArray, QByteArray> saved;
	QList<int> batches;
	QList<QByteArray> order;
	QSemaphore entered;
	QSemaphore release;
	std::atomic<bool> isBlocking{false};
	std::atomic<bool> failNext{false};
};

Change SessionChange(const QByteArray& id, const QByteArray& snapshot = "snapshot")
{
	Change change;
	change.kind = Change::CK_SESSIONS;
	change.sessions.insert(id, snapshot);
	return change;
}

class CCommitClient
{
public:
	QTcpSocket socket;
	CMqttStreamFramer framer{1024 * 1024};
	CMqttPacketCodec311 codec;

	bool Connect(quint16 port, const QByteArray& clientId, bool isClean)
	{
		socket.connectToHost(QHostAddress::LocalHost, port);
		if(!socket.waitForConnected(3000)) return false;
		CMqttConnectPacket connect;
		connect.SetClientId(clientId);
		connect.SetCleanSession(isClean);
		if(!Send(connect)) return false;
		const auto reply = Receive();
		return reply && reply->GetPacketType() == CMqttPacket::PT_CONNACK &&
					static_cast<const CMqttConnackPacket&>(*reply).GetReturnCode() == CMqttConnackPacket::RC_ACCEPTED;
	}

	bool Send(const CMqttPacket& packet)
	{
		const QByteArray bytes = codec.EncodePacket(packet);
		return !bytes.isEmpty() && socket.write(bytes) == bytes.size();
	}

	CMqttPacketUniquePtr Receive(int timeoutMs = 5000)
	{
		QElapsedTimer timer;
		timer.start();
		while(timer.elapsed() < timeoutMs){
			QCoreApplication::processEvents();
			framer.AppendData(socket.readAll());
			QByteArray frame;
			const auto status = framer.TakeFrame(frame);
			if(status == CMqttStreamFramer::FS_FRAME){
				QString error;
				return codec.DecodePacket(frame, error);
			}
			if(status != CMqttStreamFramer::FS_NEED_MORE) return nullptr;
			QTest::qWait(5);
		}
		return nullptr;
	}

	bool Subscribe(quint16 packetId, const QByteArray& filter, int qos)
	{
		if(!Send(CMqttSubscribePacket(packetId, {{filter, qos}}))) return false;
		const auto reply = Receive();
		return reply && reply->GetPacketType() == CMqttPacket::PT_SUBACK;
	}
};

} // namespace


void CMqttCommitTest::SequencerGroupCommit()
{
	CBlockingStore store;
	CMqttCommitSequencer sequencer;
	sequencer.Reset(&store);
	store.isBlocking = true;
	const quint64 first = sequencer.Submit(SessionChange("a"));
	std::atomic<bool> isFirstCommitted{false};
	std::thread leader([&](){ isFirstCommitted = sequencer.Wait(first); });
	const bool isWriting = store.entered.tryAcquire(1, 5000);
	// Changes that arrive during a write are committed together by the next leader.
	QList<quint64> tickets;
	for(const QByteArray id : {QByteArray("b"), QByteArray("c"), QByteArray("d")}) tickets.append(sequencer.Submit(SessionChange(id)));
	std::atomic<int> committedCount{0};
	std::vector<std::thread> followers;
	for(const quint64 ticket : tickets){
		followers.emplace_back([&, ticket](){ if(sequencer.Wait(ticket)) ++committedCount; });
	}
	QTest::qWait(50);
	const quint64 committedDuringWrite = sequencer.GetCommittedTicket();
	store.isBlocking = false;
	store.release.release();
	leader.join();
	for(auto& follower : followers) follower.join();
	QVERIFY(isWriting);
	QCOMPARE(committedDuringWrite, quint64(0));
	QVERIFY(isFirstCommitted);
	QCOMPARE(committedCount.load(), 3);
	QCOMPARE(store.batches, QList<int>({1, 3}));
	QCOMPARE(store.order, QList<QByteArray>({"a", "b", "c", "d"}));
	QCOMPARE(sequencer.GetCommittedTicket(), tickets.last());
	QVERIFY(!sequencer.IsFailed());
}


void CMqttCommitTest::SequencerFailureIsSticky()
{
	CBlockingStore store;
	CMqttCommitSequencer sequencer;
	sequencer.Reset(&store);
	const quint64 first = sequencer.Submit(SessionChange("a"));
	QVERIFY(sequencer.Wait(first));
	store.failNext = true;
	const quint64 second = sequencer.Submit(SessionChange("b"));
	const quint64 third = sequencer.Submit(SessionChange("c"));
	QVERIFY(!sequencer.Wait(second));
	QVERIFY(!sequencer.Wait(third));
	QVERIFY(sequencer.IsFailed());
	// No change after a failed commit is written, the committed one stays committed.
	const quint64 fourth = sequencer.Submit(SessionChange("d"));
	QVERIFY(!sequencer.Wait(fourth));
	QVERIFY(sequencer.Wait(first));
	QCOMPARE(sequencer.GetCommittedTicket(), first);
	QVERIFY(store.saved.contains("a"));
	QVERIFY(!store.saved.contains("b") && !store.saved.contains("c") && !store.saved.contains("d"));
	sequencer.Reset(&store);
	QVERIFY(!sequencer.IsFailed());
	const quint64 fifth = sequencer.Submit(SessionChange("e"));
	QVERIFY(sequencer.Wait(fifth));
	QVERIFY(store.saved.contains("e"));
}


void CMqttCommitTest::SequencerEmptyTicket()
{
	CBlockingStore store;
	CMqttCommitSequencer sequencer;
	sequencer.Reset(&store);
	const quint64 first = sequencer.SubmitEmpty();
	QCOMPARE(sequencer.GetCommittedTicket(), first);
	store.isBlocking = true;
	const quint64 second = sequencer.Submit(SessionChange("a"));
	std::atomic<bool> isSecondCommitted{false};
	std::thread leader([&](){ isSecondCommitted = sequencer.Wait(second); });
	const bool isWriting = store.entered.tryAcquire(1, 5000);
	// An empty ticket behind a write is committed after it, without a store call.
	const quint64 third = sequencer.SubmitEmpty();
	const quint64 committedDuringWrite = sequencer.GetCommittedTicket();
	store.isBlocking = false;
	store.release.release();
	leader.join();
	QVERIFY(isWriting);
	QVERIFY(committedDuringWrite < third);
	QVERIFY(isSecondCommitted);
	QVERIFY(sequencer.Wait(third));
	QCOMPARE(sequencer.GetCommittedTicket(), third);
	QCOMPARE(store.batches, QList<int>({1}));
}


void CMqttCommitTest::SequencerIncomingEventResult()
{
	CBlockingStore store;
	CMqttCommitSequencer sequencer;
	sequencer.Reset(&store);
	Change reservation;
	reservation.kind = Change::CK_INCOMING_EVENT;
	reservation.clientId = "client";
	reservation.packetId = 5;
	reservation.fingerprint = QByteArray(32, 'f');
	Change refused = reservation;
	refused.packetId = 99;
	const quint64 first = sequencer.Submit(reservation);
	const quint64 second = sequencer.Submit(refused);
	const quint64 third = sequencer.Submit(SessionChange("a"));
	QByteArray firstId, secondId;
	QVERIFY(sequencer.Wait(first, &firstId));
	QCOMPARE(firstId, QByteArray(16, char(5)));
	// A refused reservation fails only its own delivery, not the batch.
	QVERIFY(sequencer.Wait(second, &secondId));
	QVERIFY(secondId.isEmpty());
	QVERIFY(sequencer.Wait(third));
	QVERIFY(store.saved.contains("a"));
	QCOMPARE(store.batches, QList<int>({3}));
}


void CMqttCommitTest::SessionWaitsForCommit()
{
	CMqttSession session("s", false, 10, 10);
	session.SetOnline(true);
	session.EnqueueMessage(CMqttMessage("t", "1", 1), 0);
	session.EnqueueMessage(CMqttMessage("t", "2", 1), 5);
	session.EnqueueMessage(CMqttMessage("t", "3", 0), 0);
	auto sent = session.TakeMessagesToSend(4);
	QCOMPARE(sent.size(), qsizetype(1));
	QCOMPARE(sent.first().message.GetPayload(), QByteArray("1"));
	// The queue keeps its order: a message without a ticket waits behind an uncommitted one.
	QVERIFY(session.TakeMessagesToSend(4).isEmpty());
	sent = session.TakeMessagesToSend(5);
	QCOMPARE(sent.size(), qsizetype(2));
	QCOMPARE(sent.at(0).message.GetPayload(), QByteArray("2"));
	QCOMPARE(sent.at(1).message.GetPayload(), QByteArray("3"));
	// A restored message is durable: it does not wait.
	session.EnqueueMessage(CMqttMessage("t", "4", 2), 7);
	session.SetOnline(false);
	CMqttSession restored("s", false, 10, 10);
	QVERIFY(restored.RestoreSnapshot(session.SaveSnapshot()));
	restored.SetOnline(true);
	QCOMPARE(restored.TakeMessagesToSend(0).size(), qsizetype(1));
}


void CMqttCommitTest::BrokerCommitsOutsideRegistryLock()
{
	CBlockingStore store;
	CMqttBrokerConfig config;
	config.isAnonymousAllowed = true;
	config.threadCount = 2;
	CMqttBroker broker(config);
	broker.SetSessionStore(&store);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CCommitClient durable, volatileClient, other;
	QVERIFY(durable.Connect(broker.GetListeningPort(), "durable", false));
	QVERIFY(durable.Subscribe(1, "t/#", 1));
	QVERIFY(volatileClient.Connect(broker.GetListeningPort(), "volatile", true));
	QVERIFY(volatileClient.Subscribe(1, "t/#", 1));
	QVERIFY(other.Connect(broker.GetListeningPort(), "other", true));
	store.Drain();
	store.isBlocking = true;

	// The publication reaches a durable session, so it waits for its commit.
	std::atomic<int> published{-1};
	std::thread publisher([&](){ published = broker.PublishMessage(CMqttMessage("t/1", "payload", 1)) ? 1 : 0; });
	const bool isWriting = store.entered.tryAcquire(1, 5000);

	// The registry is free during the write: a status query and another client get answers.
	auto count = std::async(std::launch::async, [&](){ return broker.GetConnectionCount(); });
	const bool isCountAnswered = count.wait_for(std::chrono::seconds(3)) == std::future_status::ready;
	const bool isPingSent = other.Send(CMqttPacket(CMqttPacket::PT_PINGREQ));
	const auto pong = other.Receive(3000);
	// A clean subscriber flushes its queue after SUBACK, but the delivery is not committed yet.
	const bool isSubscribed = volatileClient.Subscribe(2, "x/#", 0);
	const auto early = volatileClient.Receive(300);
	const int publishedDuringWrite = published.load();

	store.isBlocking = false;
	store.release.release();
	publisher.join();

	QVERIFY(isWriting);
	QVERIFY(isCountAnswered);
	QCOMPARE(count.get(), 3);
	QVERIFY(isPingSent);
	QVERIFY(pong && pong->GetPacketType() == CMqttPacket::PT_PINGRESP);
	QVERIFY(isSubscribed);
	QVERIFY(!early);
	QCOMPARE(publishedDuringWrite, -1);
	QCOMPARE(published.load(), 1);
	for(auto* client : {&volatileClient, &durable}){
		const auto delivery = client->Receive();
		QVERIFY(delivery && delivery->GetPacketType() == CMqttPacket::PT_PUBLISH);
		QCOMPARE(static_cast<const CMqttPublishPacket&>(*delivery).GetApplicationMessage().GetPayload(), QByteArray("payload"));
	}
	broker.Stop();
}


void CMqttCommitTest::PostgresGroupCommit()
{
	if(qEnvironmentVariable("MQTT_PG_TEST") != QStringLiteral("1")) QSKIP("Requires isolated migrated TLS PostgreSQL database");
	icomp::TSimComponentWrap<CMqttPostgresStoreComp> store;
	QVERIFY(store.SetStringAttr("Database", qEnvironmentVariable("MQTT_PG_DATABASE")));
	QVERIFY(store.SetStringAttr("Host", qEnvironmentVariable("MQTT_PG_HOST")));
	QVERIFY(store.SetIntAttr("Port", qEnvironmentVariableIntValue("MQTT_PG_PORT")));
	QVERIFY(store.SetStringAttr("User", qEnvironmentVariable("MQTT_PG_USER")));
	QVERIFY(store.SetIntAttr("PoolSize", 2));
	store.InitComponent();
	const QByteArray id = QByteArray("group-") + QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	const QByteArray other = id + "-other";
	const QByteArray topic = id + "/retained";
	CMqttSession session(id, false, 2, 20);
	const QByteArray first = session.SaveSnapshot();
	session.SetSubscription("a/#", 1);
	const QByteArray second = session.SaveSnapshot();
	const QByteArray otherSnapshot = CMqttSession(other, false, 2, 20).SaveSnapshot();
	const QByteArray fingerprint = QCryptographicHash::hash("group", QCryptographicHash::Sha256);

	QList<Change> batch;
	batch.append(SessionChange(id, first));
	Change reservation;
	reservation.kind = Change::CK_INCOMING_EVENT;
	reservation.clientId = id;
	reservation.packetId = 17;
	reservation.fingerprint = fingerprint;
	batch.append(reservation);
	Change conflicting = reservation;
	conflicting.fingerprint = QByteArray(32, 'y');
	batch.append(conflicting);
	Change publication;
	publication.kind = Change::CK_PUBLICATION;
	publication.hasRetained = true;
	publication.retained = CMqttMessage(topic, "first", 1, true);
	publication.sessions.insert(other, otherSnapshot);
	batch.append(publication);
	publication.sessions.clear();
	publication.retained = CMqttMessage(topic, "second", 1, true);
	batch.append(publication);
	batch.append(SessionChange(id, second));
	QVERIFY(store.CommitChanges(batch));
	QCOMPARE(batch.at(1).eventId.size(), qsizetype(16));
	// The conflicting reservation is refused without failing the batch.
	QVERIFY(batch.at(2).eventId.isEmpty());
	QHash<QByteArray, QByteArray> sessions;
	QVERIFY(store.LoadSessions(sessions));
	QCOMPARE(sessions.value(id), second);
	QCOMPARE(sessions.value(other), otherSnapshot);
	QList<CMqttMessage> messages;
	QVERIFY(store.TryGetRetainedMessages(topic, messages));
	QCOMPARE(messages.size(), qsizetype(1));
	QCOMPARE(messages.first().GetPayload(), QByteArray("second"));
	QByteArray repeated;
	QVERIFY(store.BeginIncomingEvent(id, 17, fingerprint, repeated));
	QCOMPARE(repeated, batch.at(1).eventId);

	// A failing change rolls the whole batch back, also its earlier changes.
	QList<Change> failing;
	failing.append(SessionChange(id, first));
	Change unknownCompletion;
	unknownCompletion.kind = Change::CK_PUBLICATION;
	unknownCompletion.completeIncomingId = QUuid::createUuid().toRfc4122();
	failing.append(unknownCompletion);
	QVERIFY(!store.CommitChanges(failing));
	QVERIFY(store.LoadSessions(sessions));
	QCOMPARE(sessions.value(id), second);

	// A session deleted inside a batch takes its reservations with it, although a later change writes it again.
	QList<Change> recreate;
	Change again = reservation;
	again.packetId = 18;
	recreate.append(again);
	Change removal;
	removal.kind = Change::CK_REMOVE_SESSION;
	removal.clientId = id;
	recreate.append(removal);
	recreate.append(SessionChange(id, first));
	QVERIFY(store.CommitChanges(recreate));
	QCOMPARE(recreate.at(0).eventId.size(), qsizetype(16));
	QVERIFY(store.LoadSessions(sessions));
	QCOMPARE(sessions.value(id), first);
	QVERIFY(store.BeginIncomingEvent(id, 18, fingerprint, repeated));
	QVERIFY(repeated != recreate.at(0).eventId);

	QVERIFY(store.RemoveSession(id));
	QVERIFY(store.RemoveSession(other));
	QVERIFY(store.SetRetainedMessage(CMqttMessage(topic, QByteArray(), 0, true)));
}


I_ADD_TEST(CMqttCommitTest);
