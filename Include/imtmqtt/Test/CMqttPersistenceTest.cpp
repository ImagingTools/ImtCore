// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CMqttPersistenceTest.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QDataStream>
#include <QtCore/QIODevice>
#include <QtCore/QCryptographicHash>
#include <QtCore/QElapsedTimer>
#include <QtCore/QMutex>
#include <QtCore/QMutexLocker>
#include <atomic>
#include <QtCore/QUuid>
#include <QtNetwork/QTcpSocket>
#include <icomp/TSimComponentWrap.h>
#include <imtmqtt/CMqttBroker.h>
#include <imtmqtt/CMqttAckPacket.h>
#include <imtmqtt/CMqttConnectPacket.h>
#include <imtmqtt/CMqttPacketCodec311.h>
#include <imtmqtt/CMqttPostgresStoreComp.h>
#include <imtmqtt/CMqttPublishPacket.h>
#include <imtmqtt/CMqttStreamFramer.h>
#include <imtmqtt/CMqttSubackPacket.h>
#include <imtmqtt/CMqttMemorySessionStoreComp.h>
#include <imtmqtt/CMqttMemoryRetainedStoreComp.h>
#include <imtmqtt/CMqttWillRecord.h>
#include <imtmqtt/IMqttIdempotentMessageSink.h>

using namespace imtmqtt;

// Pump the listener's event loop as well as the client socket's event loop.
class CPersistenceClient
{
public:
	QTcpSocket socket;
	CMqttStreamFramer framer{1024 * 1024};
	CMqttPacketCodec311 codec;

	bool Connect(quint16 port)
	{
		socket.connectToHost(QHostAddress::LocalHost, port);
		return socket.waitForConnected(3000);
	}

	bool Send(const CMqttPacket& packet)
	{
		const QByteArray bytes = codec.EncodePacket(packet);
		return !bytes.isEmpty() && socket.write(bytes) == bytes.size();
	}

	CMqttPacketUniquePtr Receive()
	{
		QElapsedTimer timer;
		timer.start();
		while(timer.elapsed() < 5000){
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
};

class CFailingSessionStore: public IMqttSessionStore
{
public:
	bool LoadSessions(QHash<QByteArray, QByteArray>& sessions) override { sessions.clear(); return true; }
	bool SaveSession(const QByteArray&, const QByteArray&) override { return false; }
	bool RemoveSession(const QByteArray&) override { return true; }
};

void CMqttPersistenceTest::SnapshotRoundTrip()
{
	CMqttSession source("persistent", false, 2, 20);
	source.SetSubscription("a/#", 2);
	source.SetOnline(true);
	source.SetWill(CMqttMessage("will", "not persisted", 1));
	source.EnqueueMessage(CMqttMessage("a/1", "first", 1));
	source.EnqueueMessage(CMqttMessage("a/2", "second", 2));
	source.EnqueueMessage(CMqttMessage("a/3", "third", 1));
	source.EnqueueMessage(CMqttMessage("a/4", "volatile", 0));
	const auto sent = source.TakeMessagesToSend();
	QCOMPARE(sent.size(), qsizetype(2));
	QVERIFY(source.AcknowledgePubrec(sent.at(1).packetId));
	QVERIFY(source.RegisterIncomingQos2(42));
	source.SetOnline(false);
	const QByteArray snapshot = source.SaveSnapshot();
	QVERIFY(!snapshot.isEmpty());
	CMqttSession restored("persistent", false, 2, 20);
	QVERIFY(restored.RestoreSnapshot(snapshot));
	QVERIFY(!restored.IsOnline());
	QVERIFY(!restored.HasWill());
	QCOMPARE(restored.GetOfflineSinceMs(), source.GetOfflineSinceMs());
	QCOMPARE(restored.GetSubscriptions(), source.GetSubscriptions());
	QCOMPARE(restored.GetQueuedMessageCount(), 1);
	QVERIFY(restored.HasIncomingQos2(42));
	QVERIFY(!restored.RegisterIncomingQos2(42));
	QCOMPARE(restored.GetPacketIdsToRelease(), QList<quint16>{sent.at(1).packetId});
	const auto resend = restored.GetMessagesToResend();
	QCOMPARE(resend.size(), qsizetype(1));
	QCOMPARE(resend.first().packetId, sent.first().packetId);
	QVERIFY(resend.first().isDuplicate);
	QVERIFY(restored.AcknowledgePuback(sent.first().packetId));
	QVERIFY(restored.AcknowledgePubcomp(sent.at(1).packetId));
	restored.SetOnline(true);
	const auto next = restored.TakeMessagesToSend();
	QCOMPARE(next.size(), qsizetype(1));
	QCOMPARE(next.first().message.GetPayload(), QByteArray("third"));
	QVERIFY(next.first().packetId != sent.first().packetId && next.first().packetId != sent.at(1).packetId);
}

void CMqttPersistenceTest::InvalidSnapshot()
{
	CMqttSession source("persistent", false, 2, 20);
	source.SetSubscription("a/#", 2);
	const QByteArray snapshot = source.SaveSnapshot();
	CMqttSession target("persistent", false, 2, 20);
	target.SetSubscription("keep", 1);
	for(int length = 0; length < snapshot.size(); ++length){
		QVERIFY(!target.RestoreSnapshot(snapshot.left(length)));
		QCOMPARE(target.GetSubscriptions().value("keep"), 1);
	}
	QVERIFY(!target.RestoreSnapshot(snapshot + 'x'));
	CMqttSession other("other", false, 2, 20);
	QVERIFY(!other.RestoreSnapshot(snapshot));
	CMqttSession clean("persistent", true, 2, 20);
	QVERIFY(!clean.RestoreSnapshot(snapshot));
}

void CMqttPersistenceTest::RestartWithStoredSession()
{
	icomp::TSimComponentWrap<CMqttMemorySessionStoreComp> store;
	store.InitComponent();
	icomp::TSimComponentWrap<CMqttMemoryRetainedStoreComp> retained;
	QVERIFY(retained.SetIntAttr("MaxMessages", 100));
	retained.InitComponent();
	CMqttBrokerConfig config;
	config.isAnonymousAllowed = true;
	config.threadCount = 1;
	CMqttConnectPacket connect;
	connect.SetClientId("persistent");
	connect.SetCleanSession(false);
	{
		CMqttBroker broker(config);
		broker.SetSessionStore(&store);
		broker.SetRetainedStore(&retained);
		QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
		CPersistenceClient client;
		QVERIFY(client.Connect(broker.GetListeningPort()));
		QVERIFY(client.Send(connect));
		auto reply = client.Receive();
		QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_CONNACK);
		QVERIFY(!static_cast<CMqttConnackPacket&>(*reply).IsSessionPresent());
		QVERIFY(client.Send(CMqttSubscribePacket(1, {{"persist/#", 1}})));
		reply = client.Receive();
		QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_SUBACK);
		QVERIFY(client.Send(CMqttPacket(CMqttPacket::PT_DISCONNECT)));
		QTRY_VERIFY(!broker.IsClientConnected("persistent"));
		QVERIFY(broker.PublishMessage(CMqttMessage("persist/topic", "queued", 1, true)));
		broker.Stop();
	}
	{
		CMqttBroker broker(config);
		broker.SetSessionStore(&store);
		broker.SetRetainedStore(&retained);
		QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
		QCOMPARE(broker.GetSessionCount(), 1);
		CPersistenceClient client;
		QVERIFY(client.Connect(broker.GetListeningPort()));
		QVERIFY(client.Send(connect));
		auto reply = client.Receive();
		QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_CONNACK);
		QVERIFY(static_cast<CMqttConnackPacket&>(*reply).IsSessionPresent());
		reply = client.Receive();
		QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_PUBLISH);
		const auto& publish = static_cast<CMqttPublishPacket&>(*reply);
		QCOMPARE(publish.GetApplicationMessage().GetPayload(), QByteArray("queued"));
		QVERIFY(!publish.GetApplicationMessage().IsRetain());
		const auto retainedMessages = retained.GetRetainedMessages("persist/#");
		QCOMPARE(retainedMessages.size(), qsizetype(1));
		QVERIFY(retainedMessages.first().IsRetain());
		broker.Stop();
	}
}

void CMqttPersistenceTest::FailedCheckpointRefusesConnect()
{
	CFailingSessionStore store;
	CMqttBrokerConfig config;
	config.isAnonymousAllowed = true;
	config.threadCount = 1;
	CMqttBroker broker(config);
	broker.SetSessionStore(&store);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CPersistenceClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	CMqttConnectPacket packet;
	packet.SetClientId("fail");
	packet.SetCleanSession(false);
	QVERIFY(client.Send(packet));
	auto reply = client.Receive();
	QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_CONNACK);
	QCOMPARE(static_cast<CMqttConnackPacket&>(*reply).GetReturnCode(), CMqttConnackPacket::RC_SERVER_UNAVAILABLE);
}

void CMqttPersistenceTest::PostgresRoundTrip()
{
	if(qEnvironmentVariable("MQTT_PG_TEST") != QStringLiteral("1")){
		QSKIP("Set MQTT_PG_TEST=1 with an isolated, migrated TLS PostgreSQL database");
	}
	const QByteArray id = QByteArray("test-") + QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	const QByteArray topic = id + "/retained";
	CMqttSession source(id, false, 2, 20);
	source.SetSubscription(topic, 1);
	source.EnqueueMessage(CMqttMessage(topic, "offline", 1));
	const auto snapshot = source.SaveSnapshot();
	auto configure = [](icomp::TSimComponentWrap<CMqttPostgresStoreComp>& store){
		return store.SetStringAttr("Database", qEnvironmentVariable("MQTT_PG_DATABASE")) &&
			store.SetStringAttr("Host", qEnvironmentVariable("MQTT_PG_HOST")) &&
			store.SetIntAttr("Port", qEnvironmentVariableIntValue("MQTT_PG_PORT")) &&
			store.SetStringAttr("User", qEnvironmentVariable("MQTT_PG_USER"));
	};
	{
		icomp::TSimComponentWrap<CMqttPostgresStoreComp> store;
		QVERIFY(configure(store));
		store.InitComponent();
		QVERIFY(store.SaveSession(id, snapshot));
		QVERIFY(store.SetRetainedMessage(CMqttMessage(topic, "retained", 2, true)));
	}
	{
		icomp::TSimComponentWrap<CMqttPostgresStoreComp> store;
		QVERIFY(configure(store));
		store.InitComponent();
		QHash<QByteArray, QByteArray> sessions;
		QVERIFY(store.LoadSessions(sessions));
		QCOMPARE(sessions.value(id), snapshot);
		CMqttSession restored(id, false, 2, 20);
		QVERIFY(restored.RestoreSnapshot(sessions.value(id)));
		QCOMPARE(restored.GetQueuedMessageCount(), 1);
		QList<CMqttMessage> messages;
		QVERIFY(store.TryGetRetainedMessages(topic, messages));
		QCOMPARE(messages.size(), qsizetype(1));
		QCOMPARE(messages.first().GetPayload(), QByteArray("retained"));
		QVERIFY(store.SetRetainedMessage(CMqttMessage(topic, QByteArray(), 0, true)));
		QVERIFY(store.RemoveSession(id));
		QVERIFY(store.LoadSessions(sessions));
		QVERIFY(!sessions.contains(id));
		QVERIFY(store.TryGetRetainedMessages(topic, messages));
		QVERIFY(messages.isEmpty());
	}
}

class CRecoverySink: public IMqttIdempotentMessageSink
{
public:
	mutable QList<QByteArray> events;
	mutable int legacyCalls = 0;
	bool fail = false;
	SinkResult ProcessMessage(const CMqttClientInfo&, const CMqttMessage&) const override
	{
		++legacyCalls;
		return fail ? SR_FAILED : SR_ACCEPTED;
	}
	SinkResult ProcessMessageOnce(const QByteArray& id, const CMqttClientInfo&, const CMqttMessage&) const override
	{
		events.append(id);
		return fail ? SR_FAILED : SR_ACCEPTED;
	}
};

void CMqttPersistenceTest::RecoverWillAndExpiry()
{
	icomp::TSimComponentWrap<CMqttMemorySessionStoreComp> store;
	store.InitComponent();
	const qint64 heartbeat = QDateTime::currentMSecsSinceEpoch() - 60000;
	QVERIFY(store.SaveHeartbeat(heartbeat));
	// Version 1 online snapshot is deliberately old: crash recovery uses heartbeat.
	QByteArray oldSnapshot;
	QDataStream out(&oldSnapshot, QIODevice::WriteOnly);
	out.setVersion(QDataStream::Qt_6_0);
	out << quint32(0x4d515453) << quint16(1) << QByteArray("expired") << qint64(0) << quint16(1);
	for(int i = 0; i < 5; ++i) out << quint32(0);
	QVERIFY(store.SaveSession("expired", oldSnapshot));
	CMqttSession subscription("receiver", false, 2, 20);
	subscription.SetSubscription("will/#", 2);
	QVERIFY(store.SaveSession("receiver", subscription.SaveSnapshot()));
	CMqttWillRecord will;
	will.client.SetClientId("crashed-clean");
	will.client.SetProtocolLevel(4);
	will.client.SetCleanSession(true);
	will.message = CMqttMessage("will/a", "lost", 2, false);
	const auto eventId = QUuid::createUuid().toRfc4122();
	IMqttSessionStore::ConnectionChange change;
	change.clientId = "crashed-clean";
	change.willId = eventId;
	change.willRecord = will.Encode();
	QVERIFY(store.CommitConnection(change));
	CRecoverySink sink;
	CMqttBrokerConfig config;
	config.isAnonymousAllowed = true;
	config.threadCount = 1;
	config.sessionExpirySec = 10;
	// First recovery fails: journal record must remain.
	sink.fail = true;
	{
		CMqttBroker broker(config);
		broker.SetSessionStore(&store);
		broker.SetMessageSink(&sink);
		QVERIFY(!broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	}
	QHash<QByteArray, QByteArray> records;
	qint64 actualHeartbeat = 0;
	QVERIFY(store.LoadRecovery(records, actualHeartbeat));
	QCOMPARE(records.value(eventId), will.Encode());
	sink.fail = false;
	{
		CMqttBroker broker(config);
		broker.SetSessionStore(&store);
		broker.SetMessageSink(&sink);
		QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
		QCOMPARE(broker.GetSessionCount(), 1);
		QVERIFY(store.LoadRecovery(records, actualHeartbeat));
		QVERIFY(records.isEmpty());
		QCOMPARE(sink.events, (QList<QByteArray>{eventId, eventId}));
		QCOMPARE(sink.legacyCalls, 0);
		broker.Stop();
	}
	QHash<QByteArray, QByteArray> sessions;
	QVERIFY(store.LoadSessions(sessions));
	QVERIFY(!sessions.contains("expired"));
	CMqttSession restored("receiver", false, 2, 20);
	QVERIFY(restored.RestoreSnapshot(sessions.value("receiver")));
	QCOMPARE(restored.GetQueuedMessageCount(), 1);
	restored.SetOnline(true);
	QCOMPARE(restored.TakeMessagesToSend().first().message.GetPayload(), QByteArray("lost"));
	{
		CMqttBroker broker(config);
		broker.SetSessionStore(&store);
		broker.SetMessageSink(&sink);
		QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
		QCOMPARE(sink.events.size(), qsizetype(2));
	}
}

void CMqttPersistenceTest::GracefulShutdownDropsWill()
{
	icomp::TSimComponentWrap<CMqttMemorySessionStoreComp> store;
	store.InitComponent();
	CMqttBrokerConfig config;
	config.isAnonymousAllowed = true;
	config.threadCount = 1;
	CMqttBroker broker(config);
	broker.SetSessionStore(&store);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CPersistenceClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	CMqttConnectPacket packet;
	packet.SetClientId("clean-with-will");
	packet.SetCleanSession(true);
	packet.SetWill(CMqttMessage("will/x", "not sent", 1));
	QVERIFY(client.Send(packet));
	auto reply = client.Receive();
	QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_CONNACK);
	QHash<QByteArray, QByteArray> records;
	qint64 heartbeat = 0;
	QVERIFY(store.LoadRecovery(records, heartbeat));
	QCOMPARE(records.size(), qsizetype(1));
	broker.Stop();
	QVERIFY(store.LoadRecovery(records, heartbeat));
	QVERIFY(records.isEmpty());
}

void CMqttPersistenceTest::PostgresAtomicPublication()
{
	if(qEnvironmentVariable("MQTT_PG_TEST") != QStringLiteral("1")) QSKIP("Requires isolated migrated TLS PostgreSQL database");
	icomp::TSimComponentWrap<CMqttPostgresStoreComp> store;
	QVERIFY(store.SetStringAttr("Database", qEnvironmentVariable("MQTT_PG_DATABASE")));
	QVERIFY(store.SetStringAttr("Host", qEnvironmentVariable("MQTT_PG_HOST")));
	QVERIFY(store.SetIntAttr("Port", qEnvironmentVariableIntValue("MQTT_PG_PORT")));
	QVERIFY(store.SetStringAttr("User", qEnvironmentVariable("MQTT_PG_USER")));
	QVERIFY(store.SetIntAttr("PoolSize", 2));
	store.InitComponent();
	const QByteArray id = QByteArray("atomic-") + QUuid::createUuid().toByteArray(QUuid::WithoutBraces);
	const QByteArray other = id + "-other";
	const QByteArray topic = id + "/retained";
	CMqttSession source(id, false, 2, 20);
	const auto before = source.SaveSnapshot();
	QVERIFY(store.SaveSession(id, before));
	const QByteArray fingerprint = QCryptographicHash::hash("test", QCryptographicHash::Sha256);
	QByteArray eventId, repeated;
	QVERIFY(store.BeginIncomingEvent(id, 17, fingerprint, eventId));
	QVERIFY(store.BeginIncomingEvent(id, 17, fingerprint, repeated));
	QCOMPARE(repeated, eventId);
	QVERIFY(!store.BeginIncomingEvent(id, 17, QByteArray(32, 'x'), repeated));
	QVERIFY(source.RegisterIncomingQos2(17));
	const auto after = source.SaveSnapshot();
	const CMqttMessage retained(topic, "payload", 2, true);
	// Invalid snapshot fails a CHECK after retained insert; everything rolls back.
	QVERIFY(!store.CommitPublication({{id, after}, {other, QByteArray()}}, &retained, {}, eventId));
	QHash<QByteArray, QByteArray> snapshots;
	QVERIFY(store.LoadSessions(snapshots));
	QCOMPARE(snapshots.value(id), before);
	QVERIFY(!snapshots.contains(other));
	QList<CMqttMessage> messages;
	QVERIFY(store.TryGetRetainedMessages(topic, messages));
	QVERIFY(messages.isEmpty());
	QVERIFY(store.BeginIncomingEvent(id, 17, fingerprint, repeated));
	QCOMPARE(repeated, eventId);
	QVERIFY(store.CommitPublication({{id, after}}, &retained, {}, eventId));
	QVERIFY(store.LoadSessions(snapshots));
	QCOMPARE(snapshots.value(id), after);
	QVERIFY(store.TryGetRetainedMessages(topic, messages));
	QCOMPARE(messages.size(), qsizetype(1));
	QVERIFY(store.BeginIncomingEvent(id, 17, fingerprint, repeated));
	QVERIFY(repeated != eventId); // reservation completed atomically
	QVERIFY(store.RemoveSession(id)); // cascade removes the test reservation
	QVERIFY(store.SetRetainedMessage(CMqttMessage(topic, QByteArray(), 0, true)));
}

void CMqttPersistenceTest::RecoverWillWithFullQueue()
{
	icomp::TSimComponentWrap<CMqttMemorySessionStoreComp> store;
	store.InitComponent();
	CMqttSession subscription("receiver", false, 1, 1);
	subscription.SetSubscription("a", 1);
	QCOMPARE(subscription.EnqueueMessage(CMqttMessage("a", "queued", 1)), CMqttSession::ER_QUEUED);
	QVERIFY(store.SaveSession("receiver", subscription.SaveSnapshot()));
	CMqttWillRecord will;
	will.client.SetClientId("crashed");
	will.client.SetProtocolLevel(4);
	will.client.SetCleanSession(true);
	will.message = CMqttMessage("a", "will", 1);
	const auto eventId = QUuid::createUuid().toRfc4122();
	IMqttSessionStore::ConnectionChange change;
	change.clientId = "crashed";
	change.willId = eventId;
	change.willRecord = will.Encode();
	QVERIFY(store.CommitConnection(change));
	CMqttBrokerConfig config;
	config.isAnonymousAllowed = true;
	config.threadCount = 1;
	config.maxQueuedMessages = 1;
	config.maxInflightMessages = 1;
	config.sessionExpirySec = 0;
	CRecoverySink sink;
	CMqttBroker broker(config);
	broker.SetSessionStore(&store);
	broker.SetMessageSink(&sink);
	// Startup must succeed rather than deadlocking on the offline subscriber.
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	QHash<QByteArray, QByteArray> wills;
	qint64 heartbeat = 0;
	QVERIFY(store.LoadRecovery(wills, heartbeat));
	QVERIFY(wills.contains(eventId));
	QVERIFY(sink.events.isEmpty());
	CPersistenceClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	CMqttConnectPacket connect;
	connect.SetClientId("receiver");
	connect.SetCleanSession(false);
	QVERIFY(client.Send(connect));
	auto reply = client.Receive();
	QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_CONNACK);
	QVERIFY(static_cast<CMqttConnackPacket&>(*reply).IsSessionPresent());
	reply = client.Receive();
	QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_PUBLISH);
	const auto& queued = static_cast<CMqttPublishPacket&>(*reply);
	QCOMPARE(queued.GetApplicationMessage().GetPayload(), QByteArray("queued"));
	QVERIFY(client.Send(CMqttAckPacket(CMqttPacket::PT_PUBACK, queued.GetPacketId())));
	// The independent Will retry timer retries the journal every second. Wait for the
	// actual durable deletion instead of using a fixed sleep.
	QTRY_VERIFY_WITH_TIMEOUT(store.LoadRecovery(wills, heartbeat) && !wills.contains(eventId), 15000);
	reply = client.Receive();
	QVERIFY(reply && reply->GetPacketType() == CMqttPacket::PT_PUBLISH);
	QCOMPARE(static_cast<CMqttPublishPacket&>(*reply).GetApplicationMessage().GetPayload(), QByteArray("will"));
	QCOMPARE(sink.events, QList<QByteArray>{eventId});
}


// In-memory simulation of the required transactional interface. Used only
// to isolate startup/shutdown policy from PostgreSQL availability, not to
// assert durability across operating-system process termination.
class CStrictPolicyTestStore: public IMqttSessionStore, public IMqttRetainedStore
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
	bool SupportsAtomicPublication() const override { return atomic; }
	bool SupportsCrashRecovery() const override { return recovery; }
	bool SupportsDurableIncomingEvents() const override { return incoming; }
	bool LoadRecovery(QHash<QByteArray, QByteArray>& wills, qint64& heartbeat) override
	{
		QMutexLocker lock(&mutex);
		wills = journal;
		heartbeat = lastHeartbeat;
		return true;
	}
	bool SaveHeartbeat(qint64 heartbeat) override
	{
		QMutexLocker lock(&mutex);
		lastHeartbeat = heartbeat;
		return true;
	}
	bool CommitConnection(const ConnectionChange& change) override
	{
		QMutexLocker lock(&mutex);
		if(change.snapshot.isEmpty()) saved.remove(change.clientId);
		else saved.insert(change.clientId, change.snapshot);
		if(!change.willId.isEmpty()) journal.insert(change.willId, change.willRecord);
		if(!change.removeWillId.isEmpty()) journal.remove(change.removeWillId);
		return true;
	}
	bool CommitPublication(const QHash<QByteArray, QByteArray>& sessions, const CMqttMessage*,
			const QByteArray& willId, const QByteArray&) override
	{
		QMutexLocker lock(&mutex);
		for(auto it = sessions.cbegin(); it != sessions.cend(); ++it) saved.insert(it.key(), it.value());
		journal.remove(willId);
		return true;
	}
	bool SetRetainedMessage(const CMqttMessage&) override { return true; }
	QList<CMqttMessage> GetRetainedMessages(const QByteArray&) const override { return {}; }
	int GetRetainedMessageCount() const override { return 0; }
	bool atomic = true;
	bool recovery = true;
	bool incoming = true;
private:
	QMutex mutex;
	QHash<QByteArray, QByteArray> saved;
	QHash<QByteArray, QByteArray> journal;
	qint64 lastHeartbeat = 0;
};

class CStrictPolicyLegacySink: public IMqttMessageSink
{
public:
	SinkResult ProcessMessage(const CMqttClientInfo&, const CMqttMessage&) const override { return SR_ACCEPTED; }
};

void CMqttPersistenceTest::DurableStartupPolicy()
{
	CMqttBrokerConfig config;
	config.isDurableStorageRequired = true;
	config.sessionExpirySec = 0;
	config.threadCount = 1;
	CStrictPolicyTestStore store, other;
	CStrictPolicyLegacySink legacy;
	const auto start = [&](const CMqttBrokerConfig& candidate, IMqttSessionStore* sessions,
			IMqttRetainedStore* retained, const IMqttMessageSink* sink = nullptr){
		CMqttBroker broker(candidate);
		broker.SetSessionStore(sessions);
		broker.SetRetainedStore(retained);
		broker.SetMessageSink(sink);
		return broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration());
	};
	QVERIFY(!start(config, nullptr, &store));
	QVERIFY(!start(config, &store, nullptr));
	QVERIFY(!start(config, &store, &other));
	QVERIFY(!start(config, &store, &store, &legacy));
	auto invalid = config;
	invalid.isAckAfterSink = false;
	QVERIFY(!start(invalid, &store, &store));
	invalid = config;
	invalid.sessionExpirySec = 1;
	QVERIFY(!start(invalid, &store, &store));
	store.atomic = false;
	QVERIFY(!start(config, &store, &store));
	store.atomic = true;
	store.recovery = false;
	QVERIFY(!start(config, &store, &store));
	store.recovery = true;
	store.incoming = false;
	QVERIFY(!start(config, &store, &store));
	store.incoming = true;
	QVERIFY(start(config, &store, &store));
	// Compatibility remains opt-in: a legacy configuration still starts.
	invalid.isDurableStorageRequired = false;
	QVERIFY(start(invalid, nullptr, nullptr, &legacy));
}


void CMqttPersistenceTest::DurableShutdownDefersWill()
{
	CMqttBrokerConfig config;
	config.isDurableStorageRequired = true;
	config.sessionExpirySec = 0;
	config.isAnonymousAllowed = true;
	config.threadCount = 1;
	CStrictPolicyTestStore store;
	CRecoverySink sink;
	QHash<QByteArray, QByteArray> wills;
	qint64 heartbeat = 0;
	QByteArray eventId;
	{
		CMqttBroker broker(config);
		broker.SetSessionStore(&store);
		broker.SetRetainedStore(&store);
		broker.SetMessageSink(&sink);
		QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
		CPersistenceClient client;
		QVERIFY(client.Connect(broker.GetListeningPort()));
		CMqttConnectPacket connect;
		connect.SetClientId("clean-will");
		connect.SetCleanSession(true);
		connect.SetWill(CMqttMessage("a", "will", 1));
		QVERIFY(client.Send(connect));
		const auto ack = client.Receive();
		QVERIFY(ack && ack->GetPacketType() == CMqttPacket::PT_CONNACK);
		QCOMPARE(static_cast<const CMqttConnackPacket&>(*ack).GetReturnCode(), CMqttConnackPacket::RC_ACCEPTED);
		QVERIFY(store.LoadRecovery(wills, heartbeat));
		QCOMPARE(wills.size(), qsizetype(1));
		eventId = wills.constBegin().key();
		broker.Stop();
		QVERIFY(store.LoadRecovery(wills, heartbeat));
		QCOMPARE(wills.size(), qsizetype(1));
		QVERIFY(wills.contains(eventId));
		QVERIFY(sink.events.isEmpty());
	}
	{
		CMqttBroker broker(config);
		broker.SetSessionStore(&store);
		broker.SetRetainedStore(&store);
		broker.SetMessageSink(&sink);
		QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
		QCOMPARE(sink.events, QList<QByteArray>{eventId});
		QVERIFY(store.LoadRecovery(wills, heartbeat));
		QVERIFY(wills.isEmpty());
		// An actual DISCONNECT must still cancel its Will in durable mode.
		CPersistenceClient client;
		QVERIFY(client.Connect(broker.GetListeningPort()));
		CMqttConnectPacket connect;
		connect.SetClientId("graceful");
		connect.SetCleanSession(true);
		connect.SetWill(CMqttMessage("a", "cancel", 1));
		QVERIFY(client.Send(connect));
		QVERIFY(client.Receive());
		QVERIFY(client.Send(CMqttPacket(CMqttPacket::PT_DISCONNECT)));
		QTRY_VERIFY(!broker.IsClientConnected("graceful"));
		QVERIFY(store.LoadRecovery(wills, heartbeat));
		QVERIFY(wills.isEmpty());
		broker.Stop();
		QCOMPARE(sink.events, QList<QByteArray>{eventId});
	}
}

class CStrictPolicyFailingSink: public IMqttIdempotentMessageSink
{
public:
	mutable std::atomic<int> calls{0};
	SinkResult ProcessMessage(const CMqttClientInfo&, const CMqttMessage&) const override
	{
		++calls;
		return SR_FAILED;
	}
	SinkResult ProcessMessageOnce(const QByteArray&, const CMqttClientInfo& info, const CMqttMessage& message) const override
	{
		return ProcessMessage(info, message);
	}
};

void CMqttPersistenceTest::DurableQos0TransientFailure()
{
	CMqttBrokerConfig config;
	config.isDurableStorageRequired = true;
	config.sessionExpirySec = 0;
	config.isAnonymousAllowed = true;
	config.threadCount = 1;
	CStrictPolicyTestStore store;
	CStrictPolicyFailingSink sink;
	CMqttBroker broker(config);
	broker.SetSessionStore(&store);
	broker.SetRetainedStore(&store);
	broker.SetMessageSink(&sink);
	QVERIFY(broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration()));
	CPersistenceClient client;
	QVERIFY(client.Connect(broker.GetListeningPort()));
	CMqttConnectPacket connect;
	connect.SetClientId("qos0");
	QVERIFY(client.Send(connect));
	QVERIFY(client.Receive());
	QVERIFY(client.Send(CMqttPublishPacket(CMqttMessage("a", "x", 0))));
	QTRY_COMPARE(client.socket.state(), QAbstractSocket::UnconnectedState);
	QCOMPARE(sink.calls.load(), 1);
}

I_ADD_TEST(CMqttPersistenceTest);
