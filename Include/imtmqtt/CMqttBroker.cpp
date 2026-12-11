// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttBroker.h>

#include <QtCore/QDateTime>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDataStream>
#include <QtCore/QIODevice>
#include <QtCore/QMutex>
#include <QtCore/QSet>
#include <QtCore/QTimer>
#include <QtCore/QUuid>
#include <QtNetwork/QTcpSocket>

#include <imtmqtt/CMqttCommitSequencer.h>
#include <imtmqtt/CMqttConnectPacket.h>
#include <imtmqtt/CMqttConnection.h>
#include <imtmqtt/CMqttListener.h>
#include <imtmqtt/CMqttPacketCodec311.h>
#include <imtmqtt/CMqttSubscriptionTree.h>
#include <imtmqtt/CMqttTopicFilter.h>
#include <imtmqtt/CMqttWireTools.h>
#include <imtmqtt/CMqttWillRecord.h>
#include <imtmqtt/IMqttAuthenticator.h>
#include <imtmqtt/IMqttAuthorizer.h>
#include <imtmqtt/IMqttRetainedStore.h>
#include <imtmqtt/IMqttSessionStore.h>
#include <imtmqtt/IMqttIdempotentMessageSink.h>

namespace imtmqtt
{

struct CMqttBroker::Data
{
	struct Entry
	{
		CMqttSessionSharedPtr session;
		CMqttConnection* connection = nullptr;
		CMqttClientInfo info;
		QByteArray willId;
	};

	explicit Data(const CMqttBrokerConfig& value): config(value) {}
	const CMqttBrokerConfig config;
	CMqttPacketCodec311 codec;
	const IMqttAuthenticator* authenticator = nullptr;
	const IMqttAuthorizer* authorizer = nullptr;
	const IMqttMessageSink* sink = nullptr;
	IMqttRetainedStore* retained = nullptr;
	std::unique_ptr<CMqttListener> listener;
	QTimer expiry;
	QTimer willRetry;
	mutable QMutex mutex;
	QHash<QByteArray, Entry> clients;
	CMqttSubscriptionTree subscriptions;
	bool stopping = true;
	bool persistenceFailed = false;
	IMqttSessionStore* store = nullptr;
	QHash<QByteArray, CMqttWillRecord> pendingRetries;
	// Each admitted Will owns a slot until it is discarded or delivered.
	// Includes active connections and attempts already executing outside the lock.
	QSet<QByteArray> willSlots;
	QSet<QByteArray> willsInProgress;

	int WillSlotLimit() const
	{
		// Even when the transport limit is disabled, cap outstanding Will records.
		return config.maxConnections > 0 ? config.maxConnections : 10000;
	}

	void QueueWill(const QByteArray& id, const CMqttClientInfo& info, const CMqttMessage& message)
	{
		Q_ASSERT(!id.isEmpty() && willSlots.contains(id));
		pendingRetries.insert(id, CMqttWillRecord{info, message});
	}

	void DiscardWill(const QByteArray& id)
	{
		if(id.isEmpty()) return;
		pendingRetries.remove(id);
		willSlots.remove(id);
	}


	bool HasRecoveryStore() const { return store && store->SupportsCrashRecovery(); }

	// Durable changes. The Submit*() methods are called with the registry locked: they take the snapshots and
	// append the change to the sequencer, so the ticket order is the order of the in-memory state. They set the
	// ticket only if there is something to commit and return false on an immediate failure. The caller waits for
	// the ticket with Await() after unlocking the registry, and acknowledges nothing before that.
	CMqttCommitSequencer sequencer;
	// Retained publications that are submitted and maybe not committed yet: a subscription must see them although
	// the retained store does not have them yet. Topic -> message and ticket.
	QHash<QByteArray, QPair<CMqttMessage, quint64>> uncommittedRetained;

	bool SubmitConnection(const CMqttSession& session, quint64& ticket, const QByteArray& willId = {},
			const QByteArray& willRecord = {}, const QByteArray& removeWillId = {}, bool resetIncoming = false)
	{
		if(!HasRecoveryStore()) return SubmitSave(session, ticket);
		if(persistenceFailed) return false;
		IMqttSessionStore::Change change;
		change.kind = IMqttSessionStore::Change::CK_CONNECTION;
		change.connection.clientId = session.GetClientId();
		if(!session.IsCleanSession()){
			change.connection.snapshot = session.SaveSnapshot();
			if(change.connection.snapshot.isEmpty()){ persistenceFailed = true; return false; }
		}
		change.connection.willId = willId;
		change.connection.willRecord = willRecord;
		change.connection.removeWillId = removeWillId;
		change.connection.resetIncoming = resetIncoming;
		ticket = sequencer.Submit(change);
		return true;
	}

	bool SubmitSave(const CMqttSession& session, quint64& ticket)
	{
		if(!store || session.IsCleanSession()) return true;
		if(persistenceFailed) return false;
		IMqttSessionStore::Change change;
		change.kind = IMqttSessionStore::Change::CK_SESSIONS;
		const auto snapshot = session.SaveSnapshot();
		if(snapshot.isEmpty()){
			persistenceFailed = true;
			return false;
		}
		change.sessions.insert(session.GetClientId(), snapshot);
		ticket = sequencer.Submit(change);
		return true;
	}

	bool SubmitRemove(const QByteArray& id, quint64& ticket)
	{
		if(!store) return true;
		if(persistenceFailed) return false;
		IMqttSessionStore::Change change;
		change.kind = IMqttSessionStore::Change::CK_REMOVE_SESSION;
		change.clientId = id;
		ticket = sequencer.Submit(change);
		return true;
	}

	// Called without the registry lock. A failed commit fails the broker closed.
	bool Await(quint64 ticket, QByteArray* eventIdPtr = nullptr)
	{
		if(ticket == 0 || sequencer.Wait(ticket, eventIdPtr)) return true;
		QMutexLocker lock(&mutex);
		persistenceFailed = true;
		CloseOnPersistenceFailure();
		return false;
	}

	// The same for a caller that holds the registry lock; the sequencer never takes it.
	bool AwaitLocked(quint64 ticket)
	{
		if(ticket == 0 || sequencer.Wait(ticket)) return true;
		persistenceFailed = true;
		CloseOnPersistenceFailure();
		return false;
	}

	// Direct store call, only in Start() before any change is submitted.
	bool RemoveNow(const QByteArray& id)
	{
		if(!store) return true;
		if(persistenceFailed || !store->RemoveSession(id)){
			persistenceFailed = true;
			return false;
		}
		return true;
	}

	// Called with the registry locked. Enqueue operations also hold that lock;
	// workers may drain their own queues concurrently, which only frees space.
	bool HasPublicationCapacity(const CMqttMessage& message, const CMqttSubscriptionTree::SubscriberMap& subscribers) const
	{
		for(auto it = subscribers.cbegin(); it != subscribers.cend(); ++it){
			const auto client = clients.constFind(it.key());
			if(client != clients.cend() && qMin(message.GetQos(), it.value()) > 0 &&
					client->session->GetQueuedMessageCount() >= config.maxQueuedMessages){
				return false;
			}
		}
		return true;
	}

	void CloseOnPersistenceFailure()
	{
		if(!persistenceFailed) return;
		for(const auto& entry : clients){
			if(entry.connection) QMetaObject::invokeMethod(entry.connection, "Close", Qt::QueuedConnection, Q_ARG(int, int(CMqttConnection::CR_SHUTDOWN)));
		}
	}
};

CMqttBroker::CMqttBroker(const CMqttBrokerConfig& config, QObject* parentPtr)
	: QObject(parentPtr), m_dataPtr(std::make_unique<Data>(config))
{
	connect(&m_dataPtr->expiry, &QTimer::timeout, this, [this](){
		quint64 ticket = 0;
		{
			QMutexLocker lock(&m_dataPtr->mutex);
			if(m_dataPtr->stopping || m_dataPtr->persistenceFailed) return;
			const qint64 now = QDateTime::currentMSecsSinceEpoch();
			if(m_dataPtr->HasRecoveryStore()){
				IMqttSessionStore::Change heartbeat;
				heartbeat.kind = IMqttSessionStore::Change::CK_HEARTBEAT;
				heartbeat.heartbeatMs = now;
				ticket = m_dataPtr->sequencer.Submit(heartbeat);
			}
			if(m_dataPtr->config.sessionExpirySec > 0){
				const qint64 cutoff = now - qint64(m_dataPtr->config.sessionExpirySec) * 1000;
				for(auto it = m_dataPtr->clients.begin(); it != m_dataPtr->clients.end();){
					if(!it->connection && it->session->GetOfflineSinceMs() <= cutoff){
						if(!m_dataPtr->SubmitRemove(it.key(), ticket)){
							m_dataPtr->CloseOnPersistenceFailure();
							break;
						}
						m_dataPtr->subscriptions.RemoveClient(it.key());
						it = m_dataPtr->clients.erase(it);
					}
					else ++it;
				}
			}
		}
		// The database write runs without the registry lock.
		m_dataPtr->Await(ticket);
	});
	m_dataPtr->willRetry.setTimerType(Qt::CoarseTimer);
	connect(&m_dataPtr->willRetry, &QTimer::timeout, this, [this](){
		QHash<QByteArray, CMqttWillRecord> retry;
		{
			QMutexLocker lock(&m_dataPtr->mutex);
			if(m_dataPtr->stopping || m_dataPtr->persistenceFailed) return;
			retry = m_dataPtr->pendingRetries;
		}
		// Application callbacks must not run while the registry is locked.
		for(auto it = retry.cbegin(); it != retry.cend(); ++it){
			ProcessPendingWill(it->client, it->message, it.key());
		}
	});
}

CMqttBroker::~CMqttBroker()
{
	Stop();
}

void CMqttBroker::SetAuthenticator(const IMqttAuthenticator* ptr)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	if(m_dataPtr->stopping) m_dataPtr->authenticator = ptr;
}

void CMqttBroker::SetAuthorizer(const IMqttAuthorizer* ptr)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	if(m_dataPtr->stopping) m_dataPtr->authorizer = ptr;
}

void CMqttBroker::SetMessageSink(const IMqttMessageSink* ptr)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	if(m_dataPtr->stopping) m_dataPtr->sink = ptr;
}

void CMqttBroker::SetRetainedStore(IMqttRetainedStore* ptr)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	if(m_dataPtr->stopping) m_dataPtr->retained = ptr;
}

void CMqttBroker::SetSessionStore(IMqttSessionStore* store)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	if(m_dataPtr->stopping) m_dataPtr->store = store;
}

bool CMqttBroker::Start(const QHostAddress& address, quint16 port, const QSslConfiguration& sslConfiguration)
{
	if(IsRunning()){
		return false;
	}
	const auto& config = m_dataPtr->config;
	if(config.threadCount < 1 || config.maxConnections < 0 || config.maxPacketSize < 2 ||
			config.maxInflightMessages < 1 || config.maxQueuedMessages < 1 || config.connectTimeoutMs < 1 ||
			config.maxClientIdLength < 23 || config.maxWriteBufferSize < 0 || config.sessionExpirySec < 0){
		SendErrorMessage(0, QStringLiteral("Invalid MQTT broker configuration"));
		return false;
	}
	if(config.isDurableStorageRequired){
		const auto* store = m_dataPtr->store;
		const auto* sink = dynamic_cast<const IMqttIdempotentMessageSink*>(m_dataPtr->sink);
		if(!config.isAckAfterSink || config.sessionExpirySec != 0 || !store ||
				!m_dataPtr->retained || dynamic_cast<const IMqttRetainedStore*>(store) != m_dataPtr->retained ||
				!store->SupportsAtomicPublication() || !store->SupportsCrashRecovery() ||
				!store->SupportsDurableIncomingEvents() ||
				(m_dataPtr->sink && (!sink || !sink->SupportsIdempotentDelivery()))){
			SendErrorMessage(0, QStringLiteral("MQTT durable storage configuration is incomplete or unsafe"));
			return false;
		}
	}
	QHash<QByteArray, CMqttWillRecord> pendingWills;
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		m_dataPtr->persistenceFailed = false;
		// No worker runs yet: the store calls of the start are direct, the sequencer starts empty.
		m_dataPtr->sequencer.Reset(m_dataPtr->store);
		m_dataPtr->uncommittedRetained.clear();
		// Volatile pending Wills from earlier abnormal disconnects survive a
		// Stop/Start of this object. Durable stores reload their journal.
		if(m_dataPtr->HasRecoveryStore()) m_dataPtr->pendingRetries.clear();
		m_dataPtr->willsInProgress.clear();
		m_dataPtr->willSlots.clear();
		for(auto it = m_dataPtr->pendingRetries.cbegin(); it != m_dataPtr->pendingRetries.cend(); ++it){
			m_dataPtr->willSlots.insert(it.key());
		}
		qint64 heartbeat = 0;
		if(m_dataPtr->HasRecoveryStore()){
			QHash<QByteArray, QByteArray> records;
			if(!m_dataPtr->store->LoadRecovery(records, heartbeat)) return false;
			for(auto it = records.cbegin(); it != records.cend(); ++it){
				CMqttWillRecord record;
				if(it.key().size() != 16 || !CMqttWillRecord::Decode(it.value(), record)) return false;
				pendingWills.insert(it.key(), record);
				m_dataPtr->willSlots.insert(it.key());
			}
		}
		if(m_dataPtr->store){
			QHash<QByteArray, QByteArray> snapshots;
			if(!m_dataPtr->store->LoadSessions(snapshots)) return false;
			QHash<QByteArray, Data::Entry> restored;
			for(auto it = snapshots.cbegin(); it != snapshots.cend(); ++it){
				auto session = std::make_shared<CMqttSession>(it.key(), false, config.maxInflightMessages, config.maxQueuedMessages);
				if(!session->RestoreSnapshot(it.value(), heartbeat)) return false;
				if(config.sessionExpirySec > 0 && QDateTime::currentMSecsSinceEpoch() - session->GetOfflineSinceMs() >= qint64(config.sessionExpirySec) * 1000){
					if(!m_dataPtr->RemoveNow(it.key())) return false;
					continue;
				}
				CMqttClientInfo info;
				info.SetClientId(it.key());
				restored.insert(it.key(), Data::Entry{session, nullptr, info, {}});
			}
			// Persist the recovered offline timestamp before refreshing heartbeat.
			// Repeated crashes during restart must not restart the expiry clock.
			QHash<QByteArray, QByteArray> offlineSnapshots;
			for(auto it = restored.cbegin(); it != restored.cend(); ++it){
				const auto snapshot = it->session->SaveSnapshot();
				if(snapshot.isEmpty()) return false;
				offlineSnapshots.insert(it.key(), snapshot);
			}
			if(!m_dataPtr->store->SaveSessions(offlineSnapshots)) return false;
			for(auto it = m_dataPtr->clients.cbegin(); it != m_dataPtr->clients.cend(); ++it) m_dataPtr->subscriptions.RemoveClient(it.key());
			m_dataPtr->clients.swap(restored);
			for(auto it = m_dataPtr->clients.cbegin(); it != m_dataPtr->clients.cend(); ++it){
				const auto filters = it->session->GetSubscriptions();
				for(auto f = filters.cbegin(); f != filters.cend(); ++f) m_dataPtr->subscriptions.Subscribe(it.key(), f.key(), f.value());
			}
		}
	}
	m_dataPtr->listener = std::make_unique<CMqttListener>(*this, config.threadCount,
		config.maxConnections, config.connectTimeoutMs, this);
	m_dataPtr->listener->SetLogPtr(GetLogPtr());
	m_dataPtr->listener->SetSslConfiguration(sslConfiguration);
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		if(m_dataPtr->HasRecoveryStore() && !m_dataPtr->store->SaveHeartbeat(QDateTime::currentMSecsSinceEpoch())){
			m_dataPtr->listener.reset();
			return false;
		}
		m_dataPtr->stopping = false;
	}
	// Recover previous-process Wills before admitting network clients, except
	// capacity-blocked Wills that need an offline subscriber to drain its queue.
	for(auto it = pendingWills.cbegin(); it != pendingWills.cend(); ++it){
		{
			QMutexLocker lock(&m_dataPtr->mutex);
			if(!m_dataPtr->HasPublicationCapacity(it->message, m_dataPtr->subscriptions.Match(it->message.GetTopic()))){
				// An offline subscriber must be able to reconnect and drain its
				// queue, otherwise recovery would deadlock at startup. The Will
				// remains in the journal until a later checkpoint succeeds.
				m_dataPtr->pendingRetries.insert(it.key(), it.value());
				continue;
			}
		}
		{
			QMutexLocker lock(&m_dataPtr->mutex);
			m_dataPtr->pendingRetries.insert(it.key(), it.value());
		}
		if(!ProcessPendingWill(it->client, it->message, it.key())){
			Stop();
			return false;
		}
	}
	if(!m_dataPtr->listener->Start(address, port)){
		Stop();
		return false;
	}
	if(config.sessionExpirySec > 0 || m_dataPtr->HasRecoveryStore()){
		m_dataPtr->expiry.start(m_dataPtr->HasRecoveryStore() ? 10000 : 60000);
	}
	m_dataPtr->willRetry.start(1000);
	return true;
}

void CMqttBroker::Stop()
{
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		m_dataPtr->stopping = true;
	}
	m_dataPtr->expiry.stop();
	m_dataPtr->willRetry.stop();
	// Never hold the registry lock while joining worker threads.
	if(m_dataPtr->listener){
		m_dataPtr->listener->Stop();
		m_dataPtr->listener.reset();
	}
	QMutexLocker lock(&m_dataPtr->mutex);
	quint64 ticket = 0;
	QList<QByteArray> discardedWills;
	for(auto it = m_dataPtr->clients.begin(); it != m_dataPtr->clients.end();){
		const bool wasOnline = it->session->IsOnline();
		it->connection = nullptr;
		// Normally workers already disconnected. If an active entry remains,
		// preserve its journal in durable mode; only explicit DISCONNECT clears it.
		const bool deferWill = m_dataPtr->config.isDurableStorageRequired && wasOnline && it->session->HasWill();
		if(deferWill){
			m_dataPtr->QueueWill(it->willId, it->info, it->session->GetWill());
		}
		it->session->ClearWill();
		if(wasOnline){
			it->session->SetOnline(false);
			if(m_dataPtr->SubmitConnection(*it->session, ticket, {}, {}, deferWill ? QByteArray() : it->willId) && !deferWill){
				discardedWills.append(it->willId);
			}
		}
		it->willId.clear();
		if(it->session->IsCleanSession()){
			m_dataPtr->subscriptions.RemoveClient(it.key());
			it = m_dataPtr->clients.erase(it);
		}
		else{
			++it;
		}
	}
	// The workers are stopped: waiting with the registry locked blocks nobody.
	if(m_dataPtr->AwaitLocked(ticket)){
		for(const auto& id : discardedWills) m_dataPtr->DiscardWill(id);
	}
}

quint16 CMqttBroker::GetListeningPort() const
{
	return m_dataPtr->listener ? m_dataPtr->listener->serverPort() : 0;
}

bool CMqttBroker::IsRunning() const
{
	QMutexLocker lock(&m_dataPtr->mutex);
	return !m_dataPtr->stopping;
}

const CMqttBrokerConfig& CMqttBroker::GetConfig() const
{
	return m_dataPtr->config;
}

const IMqttPacketCodec* CMqttBroker::GetCodec(int protocolLevel) const
{
	return protocolLevel == CMqttPacket::PL_MQTT_311 ? &m_dataPtr->codec : nullptr;
}

CMqttBroker::ConnectResult CMqttBroker::ConnectClient(CMqttConnection& connection,
		const CMqttConnectPacket& packet, CMqttClientInfo& clientInfo)
{
	using Code = CMqttConnackPacket;
	ConnectResult result;
	if(clientInfo.GetClientId().isEmpty()){
		if(!packet.IsCleanSession()){
			result.returnCode = Code::RC_IDENTIFIER_REJECTED;
			return result;
		}
		clientInfo.SetClientId(QByteArrayLiteral("auto-") + QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
	}
	else if(clientInfo.GetClientId().size() > m_dataPtr->config.maxClientIdLength){
		result.returnCode = Code::RC_IDENTIFIER_REJECTED;
		return result;
	}
	if(!clientInfo.HasUserName() && !m_dataPtr->config.isAnonymousAllowed){
		result.returnCode = Code::RC_NOT_AUTHORIZED;
		return result;
	}
	if(m_dataPtr->authenticator){
		switch(m_dataPtr->authenticator->Authenticate(clientInfo, packet.HasPassword(), packet.GetPassword())){
		case IMqttAuthenticator::AR_ACCEPTED: break;
		case IMqttAuthenticator::AR_BAD_CREDENTIALS: result.returnCode = Code::RC_BAD_USER_NAME_OR_PASSWORD; return result;
		case IMqttAuthenticator::AR_NOT_AUTHORIZED: result.returnCode = Code::RC_NOT_AUTHORIZED; return result;
		case IMqttAuthenticator::AR_IDENTIFIER_REJECTED: result.returnCode = Code::RC_IDENTIFIER_REJECTED; return result;
		case IMqttAuthenticator::AR_SERVER_UNAVAILABLE: return result;
		default: return result;
		}
	}
	if(packet.HasWill() && !CanPublish(clientInfo, packet.GetWill().GetTopic())){
		result.returnCode = Code::RC_NOT_AUTHORIZED;
		return result;
	}
	CMqttClientInfo oldInfo;
	CMqttMessage oldWill;
	QByteArray oldWillId;
	bool publishWill = false;
	const auto id = clientInfo.GetClientId();
	QByteArray willId;
	quint64 ticket = 0;
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		if(m_dataPtr->stopping || m_dataPtr->persistenceFailed){
			return result;
		}
		QByteArray willRecord;
		if(packet.HasWill()){
			if(m_dataPtr->willSlots.size() >= m_dataPtr->WillSlotLimit()){
				// A replacement CONNECT can publish the old Will as well as install
				// a new one. Reject before touching the old connection or session.
				return result; // CONNACK 3 (server unavailable)
			}
			do { willId = QUuid::createUuid().toRfc4122(); }
			while(m_dataPtr->willSlots.contains(willId));
			if(m_dataPtr->HasRecoveryStore()){
				willRecord = CMqttWillRecord{clientInfo, packet.GetWill()}.Encode();
				if(willRecord.isEmpty()) return result;
			}
		}
		if(packet.IsCleanSession() && !m_dataPtr->HasRecoveryStore() && !m_dataPtr->SubmitRemove(id, ticket)){
			m_dataPtr->CloseOnPersistenceFailure();
			return result;
		}
		auto it = m_dataPtr->clients.find(id);
		if(it != m_dataPtr->clients.end()){
			if(it->connection){
				oldInfo = it->info;
				oldWillId = it->willId;
				publishWill = it->session->HasWill();
				if(publishWill){
					oldWill = it->session->GetWill();
					// Transfer active slot to pending before releasing registry ownership.
					m_dataPtr->QueueWill(oldWillId, oldInfo, oldWill);
				}
				it->session->ClearWill();
				QMetaObject::invokeMethod(it->connection, "Close", Qt::QueuedConnection,
					Q_ARG(int, int(CMqttConnection::CR_TAKEN_OVER)));
			}
			const bool expired = !it->connection && m_dataPtr->config.sessionExpirySec > 0 &&
				QDateTime::currentMSecsSinceEpoch() - it->session->GetOfflineSinceMs() >= qint64(m_dataPtr->config.sessionExpirySec) * 1000;
			if(!packet.IsCleanSession() && !it->session->IsCleanSession() && !expired){
				// An old connection may still be executing in another worker. Give
				// the replacement its own session object so late acknowledgements
				// cannot mutate the replacement's durable state. The copy loses the
				// commit tickets of its queue; that is safe because the connection
				// sends nothing before its CONNECT ticket, which is larger, commits.
				if(it->connection){
					result.sessionPtr = std::make_shared<CMqttSession>(id, false,
						m_dataPtr->config.maxInflightMessages, m_dataPtr->config.maxQueuedMessages);
					if(!result.sessionPtr->RestoreSnapshot(it->session->SaveSnapshot())){
						return ConnectResult();
					}
				}
				else{
					result.sessionPtr = it->session;
				}
				result.isSessionPresent = true;
			}
			else{
				m_dataPtr->subscriptions.RemoveClient(id);
			}
		}
		if(!result.sessionPtr){
			result.sessionPtr = std::make_shared<CMqttSession>(id, packet.IsCleanSession(),
				m_dataPtr->config.maxInflightMessages, m_dataPtr->config.maxQueuedMessages);
		}
		result.sessionPtr->ClearWill();
		if(packet.HasWill()){
			result.sessionPtr->SetWill(packet.GetWill());
		}
		result.sessionPtr->SetOnline(true);
		if(!willId.isEmpty()) m_dataPtr->willSlots.insert(willId);
		m_dataPtr->clients.insert(id, Data::Entry{result.sessionPtr, &connection, clientInfo, willId});
		if(!m_dataPtr->SubmitConnection(*result.sessionPtr, ticket, willId, willRecord, {}, !result.isSessionPresent)){
			if(!m_dataPtr->HasRecoveryStore()) m_dataPtr->DiscardWill(willId);
			m_dataPtr->clients[id].connection = nullptr;
			result.sessionPtr->SetOnline(false);
			m_dataPtr->CloseOnPersistenceFailure();
			result.sessionPtr.reset();
			result.isSessionPresent = false;
			return result;
		}
	}
	// CONNACK only after the connection change is durable; the database write runs without the registry lock.
	if(!m_dataPtr->Await(ticket)){
		QMutexLocker lock(&m_dataPtr->mutex);
		if(!m_dataPtr->HasRecoveryStore()) m_dataPtr->DiscardWill(willId);
		const auto it = m_dataPtr->clients.find(id);
		if(it != m_dataPtr->clients.end() && it->connection == &connection) it->connection = nullptr;
		result.sessionPtr->SetOnline(false);
		result.sessionPtr.reset();
		result.isSessionPresent = false;
		return result;
	}
	result.returnCode = Code::RC_ACCEPTED;
	// Application callbacks must not run under the registry lock.
	if(publishWill){
		if(!ProcessPendingWill(oldInfo, oldWill, oldWillId)) SendWarningMessage(0, QStringLiteral("MQTT takeover Will remains pending"));
	}
	return result;
}

bool CMqttBroker::CanPublish(const CMqttClientInfo& clientInfo, const QByteArray& topicName) const
{
	return !m_dataPtr->authorizer || m_dataPtr->authorizer->CanPublish(clientInfo, topicName);
}

IMqttMessageSink::SinkResult CMqttBroker::ProcessClientMessage(const CMqttClientInfo& clientInfo, const CMqttMessage& message)
{
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		if(m_dataPtr->stopping || m_dataPtr->persistenceFailed) return IMqttMessageSink::SR_FAILED;
		// Avoid an application side effect when overload is already known. The
		// definitive check is repeated under lock before changing any route.
		if(!m_dataPtr->HasPublicationCapacity(message, m_dataPtr->subscriptions.Match(message.GetTopic()))) return IMqttMessageSink::SR_FAILED;
	}
	const auto result = m_dataPtr->sink ? m_dataPtr->sink->ProcessMessage(clientInfo, message) : IMqttMessageSink::SR_IGNORED;
	if(result != IMqttMessageSink::SR_FAILED){
		if(!PublishMessage(message)) return IMqttMessageSink::SR_FAILED;
	}
	return result;
}

IMqttMessageSink::SinkResult CMqttBroker::ProcessConnectionMessage(const CMqttConnection& connection, const CMqttMessage& message)
{
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		const auto it = m_dataPtr->clients.constFind(connection.GetClientInfo().GetClientId());
		if(m_dataPtr->stopping || m_dataPtr->persistenceFailed || it == m_dataPtr->clients.cend() || it->connection != &connection){
			return IMqttMessageSink::SR_FAILED;
		}
		if(!m_dataPtr->HasPublicationCapacity(message, m_dataPtr->subscriptions.Match(message.GetTopic()))){
			return IMqttMessageSink::SR_FAILED;
		}
	}
	// Never hold the registry lock across an application callback. A concurrent
	// CONNECT may replace this connection before the callback returns.
	const auto result = m_dataPtr->sink ? m_dataPtr->sink->ProcessMessage(connection.GetClientInfo(), message) : IMqttMessageSink::SR_IGNORED;
	if(result == IMqttMessageSink::SR_FAILED) return result;
	// Recheck ownership under the same lock as the retained/fan-out commit.
	// Packet identifier zero means ownership fencing only; the early-ACK path
	// has already recorded its QoS 2 marker and must not register it twice.
	return PublishWithCheckpoint(message, &connection, 0, {}, {}) ? result : IMqttMessageSink::SR_FAILED;
}

IMqttMessageSink::SinkResult CMqttBroker::ProcessQos2Message(const CMqttConnection& connection, quint16 packetId, const CMqttMessage& message)
{
	if(packetId == 0 || message.GetQos() != 2) return IMqttMessageSink::SR_FAILED;
	QByteArray deliveryId;
	quint64 ticket = 0;
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		const auto it = m_dataPtr->clients.constFind(connection.GetClientInfo().GetClientId());
		if(m_dataPtr->stopping || m_dataPtr->persistenceFailed || it == m_dataPtr->clients.cend() || it->connection != &connection) return IMqttMessageSink::SR_FAILED;
		if(it->session->HasIncomingQos2(packetId)) return IMqttMessageSink::SR_ACCEPTED;
		if(!m_dataPtr->HasPublicationCapacity(message, m_dataPtr->subscriptions.Match(message.GetTopic()))) return IMqttMessageSink::SR_FAILED;
		// Use a stable key only when the incoming reservation can be removed in
		// the very same transaction as the QoS2 marker and retained publication.
		const bool sameStore = !message.IsRetain() || !m_dataPtr->retained ||
			dynamic_cast<IMqttRetainedStore*>(m_dataPtr->store) == m_dataPtr->retained;
		if(m_dataPtr->store && !it->session->IsCleanSession() && sameStore &&
			m_dataPtr->store->SupportsAtomicPublication() && m_dataPtr->store->SupportsDurableIncomingEvents()){
			QByteArray wire;
			QDataStream out(&wire, QIODevice::WriteOnly);
			out.setVersion(QDataStream::Qt_6_0);
			out << message.GetTopic() << message.GetPayload() << qint32(message.GetQos()) << message.IsRetain();
			if(out.status() != QDataStream::Ok) return IMqttMessageSink::SR_FAILED;
			// The reservation is ordered with the connection changes of the client: a reset by a later
			// CONNECT has a larger ticket and removes it.
			IMqttSessionStore::Change reservation;
			reservation.kind = IMqttSessionStore::Change::CK_INCOMING_EVENT;
			reservation.clientId = it.key();
			reservation.packetId = packetId;
			reservation.fingerprint = QCryptographicHash::hash(wire, QCryptographicHash::Sha256);
			ticket = m_dataPtr->sequencer.Submit(reservation);
		}
	}
	if(ticket != 0){
		// A refused reservation (conflicting fingerprint) fails only this delivery.
		if(!m_dataPtr->Await(ticket, &deliveryId) || deliveryId.size() != 16) return IMqttMessageSink::SR_FAILED;
	}
	const auto* idempotent = dynamic_cast<const IMqttIdempotentMessageSink*>(m_dataPtr->sink);
	const auto result = idempotent && !deliveryId.isEmpty() ? idempotent->ProcessMessageOnce(deliveryId, connection.GetClientInfo(), message) :
		(m_dataPtr->sink ? m_dataPtr->sink->ProcessMessage(connection.GetClientInfo(), message) : IMqttMessageSink::SR_IGNORED);
	if(result == IMqttMessageSink::SR_FAILED) return result;
	return PublishWithCheckpoint(message, &connection, packetId, {}, deliveryId) ? result : IMqttMessageSink::SR_FAILED;
}

bool CMqttBroker::PublishMessage(const CMqttMessage& message)
{
	return PublishWithCheckpoint(message, nullptr, 0, {}, {});
}

bool CMqttBroker::ProcessPendingWill(const CMqttClientInfo& info, const CMqttMessage& message, const QByteArray& willId)
{
	if(willId.isEmpty()) return ProcessClientMessage(info, message) != IMqttMessageSink::SR_FAILED;
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		// The retry timer works from a snapshot. Ignore an already completed
		// record and never invoke two callbacks concurrently for one event.
		if(!m_dataPtr->pendingRetries.contains(willId)) return true;
		if(m_dataPtr->stopping || m_dataPtr->persistenceFailed || m_dataPtr->willsInProgress.contains(willId)) return false;
		if(!m_dataPtr->HasPublicationCapacity(message, m_dataPtr->subscriptions.Match(message.GetTopic()))) return false;
		m_dataPtr->willsInProgress.insert(willId);
	}
	const auto* idempotent = dynamic_cast<const IMqttIdempotentMessageSink*>(m_dataPtr->sink);
	const auto result = idempotent ? idempotent->ProcessMessageOnce(willId, info, message) :
		(m_dataPtr->sink ? m_dataPtr->sink->ProcessMessage(info, message) : IMqttMessageSink::SR_IGNORED);
	// Only recovery-capable stores may be asked to remove a durable Will.
	const auto journalId = m_dataPtr->HasRecoveryStore() ? willId : QByteArray();
	const bool delivered = result != IMqttMessageSink::SR_FAILED && PublishWithCheckpoint(message, nullptr, 0, journalId, {});
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		m_dataPtr->willsInProgress.remove(willId);
		if(delivered) m_dataPtr->DiscardWill(willId);
		// On failure keep the reserved record even during Stop: the abnormal
		// disconnect already happened. A later Start can retry it.
	}
	return delivered;
}

bool CMqttBroker::PublishWithCheckpoint(const CMqttMessage& message, const CMqttConnection* source, quint16 packetId, const QByteArray& willId, const QByteArray& deliveryId)
{
	if(!CMqttTopicFilter::IsValidTopicName(message.GetTopic()) || !CMqttWireTools::IsValidUtf8String(message.GetTopic()) ||
			message.GetQos() < 0 || message.GetQos() > 2){
		return false;
	}
	QList<QByteArray> dropped;
	QList<QByteArray> wake;
	quint64 ticket = 0;
	bool hasUncommittedRetained = false;
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		if(m_dataPtr->stopping || m_dataPtr->persistenceFailed) return false;
		QHash<QByteArray, CMqttSessionSharedPtr> changed;
		const bool retain = message.IsRetain() && m_dataPtr->retained;
		// The retained and session interfaces must belong to the same store for
		// the retained row and all durable subscriber snapshots to share a commit.
		const bool atomic = m_dataPtr->store && m_dataPtr->store->SupportsAtomicPublication() &&
			(!retain || dynamic_cast<IMqttRetainedStore*>(m_dataPtr->store) == m_dataPtr->retained);
		CMqttSessionSharedPtr incomingSession;
		if(source){
			const auto it = m_dataPtr->clients.constFind(source->GetClientInfo().GetClientId());
			if(it == m_dataPtr->clients.cend() || it->connection != source) return false;
			if(packetId != 0){
				if(message.GetQos() != 2) return false;
				if(it->session->HasIncomingQos2(packetId)) return true;
				incomingSession = it->session;
			}
		}
		const auto subscribers = m_dataPtr->subscriptions.Match(message.GetTopic());
		// A full reliable queue is backpressure, not a successful publication.
		// Check *all* recipients before touching retained state, incoming QoS 2
		// markers or any other recipient's queue. In AckAfterSink mode a network
		// publisher is disconnected without PUBACK/PUBREC and may retransmit.
		if(!m_dataPtr->HasPublicationCapacity(message, subscribers)){
			SendWarningMessage(0, QStringLiteral("MQTT reliable publication deferred: subscriber queue full"));
			return false;
		}
		// Whether the publication changes durable state. Then its queued deliveries carry the ticket of its
		// change and are not sent before the change commits: a delivery sent before a commit that a crash loses
		// would be delivered a second time when the publisher retransmits after the restart.
		bool isDurable = false;
		if(m_dataPtr->store){
			isDurable = (incomingSession && !incomingSession->IsCleanSession()) || (retain && atomic) ||
						!willId.isEmpty() || (atomic && !deliveryId.isEmpty());
			for(auto it = subscribers.cbegin(); !isDurable && it != subscribers.cend(); ++it){
				const auto client = m_dataPtr->clients.constFind(it.key());
				isDurable = client != m_dataPtr->clients.cend() && !client->session->IsCleanSession() &&
							qMin(message.GetQos(), it.value()) > 0;
			}
		}
		// All submissions happen under the registry lock, so the next ticket is the ticket of this change.
		const quint64 tag = isDurable ? m_dataPtr->sequencer.GetNextTicket() : 0;
		if(incomingSession){
			if(!incomingSession->RegisterIncomingQos2(packetId)) return false;
			changed.insert(incomingSession->GetClientId(), incomingSession);
		}
		if(retain && !atomic && !m_dataPtr->retained->SetRetainedMessage(message)){
			if(incomingSession){
				incomingSession->ReleaseIncomingQos2(packetId);
			}
			SendWarningMessage(0, QStringLiteral("MQTT retained store refused a message"));
			return false;
		}
		for(auto it = subscribers.cbegin(); it != subscribers.cend(); ++it){
			auto client = m_dataPtr->clients.find(it.key());
			if(client == m_dataPtr->clients.end()) continue;
			CMqttMessage delivery = message;
			delivery.SetQos(qMin(message.GetQos(), it.value()));
			delivery.SetRetain(false);
			if(client->session->EnqueueMessage(delivery, tag) != CMqttSession::ER_QUEUED){
				// With the registry locked, the capacity check cannot be invalidated
				// by another enqueue. Only best-effort QoS 0 may be dropped here.
				if(delivery.GetQos() > 0){
					m_dataPtr->persistenceFailed = true;
					m_dataPtr->CloseOnPersistenceFailure();
					SendErrorMessage(0, QStringLiteral("MQTT reliable queue capacity invariant violated"));
					return false;
				}
				dropped.append(it.key());
				continue;
			}
			// A snapshot keeps no QoS 0 message: such a delivery does not change the durable session.
			if(delivery.GetQos() > 0) changed.insert(it.key(), client->session);
			if(client->connection) wake.append(it.key());
		}
		if(isDurable){
			IMqttSessionStore::Change change;
			change.kind = atomic ? IMqttSessionStore::Change::CK_PUBLICATION : IMqttSessionStore::Change::CK_SESSIONS;
			for(auto it = changed.cbegin(); it != changed.cend(); ++it){
				if(it.value()->IsCleanSession()) continue;
				const auto snapshot = it.value()->SaveSnapshot();
				if(snapshot.isEmpty()){
					m_dataPtr->persistenceFailed = true;
					m_dataPtr->CloseOnPersistenceFailure();
					// Keep the predicted ticket so that the sequencer stays consistent; it is never acknowledged.
					m_dataPtr->sequencer.SubmitEmpty();
					return false;
				}
				change.sessions.insert(it.key(), snapshot);
			}
			if(retain && atomic){
				change.hasRetained = true;
				change.retained = message;
			}
			change.removeWillId = willId;
			if(atomic) change.completeIncomingId = deliveryId;
			const bool isEmpty = change.sessions.isEmpty() && !change.hasRetained && change.removeWillId.isEmpty() &&
						change.completeIncomingId.isEmpty();
			ticket = isEmpty ? m_dataPtr->sequencer.SubmitEmpty() : m_dataPtr->sequencer.Submit(change);
			Q_ASSERT(ticket == tag);
			if(change.hasRetained){
				m_dataPtr->uncommittedRetained.insert(message.GetTopic(), qMakePair(message, ticket));
				hasUncommittedRetained = true;
			}
		}
		else{
			for(const auto& id : wake){
				const auto client = m_dataPtr->clients.constFind(id);
				QMetaObject::invokeMethod(client->connection, "FlushOutgoing", Qt::QueuedConnection);
			}
			wake.clear();
		}
	}
	if(ticket != 0){
		// The database write runs without the registry lock; nothing is acknowledged or sent before it commits.
		if(!m_dataPtr->Await(ticket)) return false;
		QMutexLocker lock(&m_dataPtr->mutex);
		if(hasUncommittedRetained){
			const auto it = m_dataPtr->uncommittedRetained.constFind(message.GetTopic());
			if(it != m_dataPtr->uncommittedRetained.cend() && it->second == ticket) m_dataPtr->uncommittedRetained.erase(it);
		}
		// A connection is removed from the registry before it is destroyed, so look it up again.
		for(const auto& id : wake){
			const auto client = m_dataPtr->clients.constFind(id);
			if(client != m_dataPtr->clients.cend() && client->connection){
				QMetaObject::invokeMethod(client->connection, "FlushOutgoing", Qt::QueuedConnection);
			}
		}
	}
	for(const auto& id : dropped){
		SendWarningMessage(0, QStringLiteral("MQTT delivery dropped for client %1").arg(QString::fromUtf8(id)));
	}
	return true;
}

QList<int> CMqttBroker::SubscribeClient(const CMqttClientInfo& info, CMqttSession& session,
		const CMqttSubscribePacket::SubscriptionList& subscriptions)
{
	QList<int> codes;
	for(const auto& sub : subscriptions){
		if((m_dataPtr->authorizer && !m_dataPtr->authorizer->CanSubscribe(info, sub.topicFilter)) ||
				!CMqttTopicFilter::IsValidTopicFilter(sub.topicFilter) || sub.qos < 0 || sub.qos > 2){
			codes.append(0x80);
			continue;
		}
		QMutexLocker lock(&m_dataPtr->mutex);
		const auto it = m_dataPtr->clients.constFind(info.GetClientId());
		if(it == m_dataPtr->clients.cend() || it->session.get() != &session || !it->connection){
			codes.append(0x80);
			continue;
		}
		QList<CMqttMessage> retained;
		QList<quint64> retainedTickets;
		if(m_dataPtr->retained && !m_dataPtr->retained->TryGetRetainedMessages(sub.topicFilter, retained)){
			// A failed storage read is not an authorization rejection. We cannot
			// promise retained delivery or a consistent checkpoint, so fail closed
			// (MQTT-4.8.0-2) rather than send a partial/successful SUBACK.
			// The connection's Checkpoint() observes this flag before writing.
			m_dataPtr->persistenceFailed = true;
			m_dataPtr->CloseOnPersistenceFailure();
			SendErrorMessage(0, QStringLiteral("MQTT retained storage read failed; restart required"));
			return codes;
		}
		retainedTickets.fill(0, retained.size());
		// A retained publication that is submitted but not committed yet is newer than the store: it replaces the
		// stored message of its topic, and its replay waits for its commit like its routed deliveries.
		for(auto pending = m_dataPtr->uncommittedRetained.cbegin(); pending != m_dataPtr->uncommittedRetained.cend(); ++pending){
			if(!CMqttTopicFilter::IsMatch(sub.topicFilter, pending.key())) continue;
			for(int i = 0; i < retained.size(); ++i){
				if(retained[i].GetTopic() == pending.key()){
					retained.removeAt(i);
					retainedTickets.removeAt(i);
					break;
				}
			}
			if(!pending->first.GetPayload().isEmpty()){
				retained.append(pending->first);
				retainedTickets.append(pending->second);
			}
		}
		// Do not grant a filter whose retained replay cannot fit. In particular,
		// leave a previous subscription unchanged on a failed resubscribe.
		const auto freeSlots = qMax(0, m_dataPtr->config.maxQueuedMessages - session.GetQueuedMessageCount());
		if(retained.size() > freeSlots){
			codes.append(0x80);
			SendWarningMessage(0, QStringLiteral("MQTT subscription refused: retained replay exceeds queue capacity"));
			continue;
		}
		m_dataPtr->subscriptions.Subscribe(info.GetClientId(), sub.topicFilter, sub.qos);
		session.SetSubscription(sub.topicFilter, sub.qos);
		codes.append(sub.qos);
		if(m_dataPtr->retained){
			// Store implementations must not call back into the broker while reading.
			for(int i = 0; i < retained.size(); ++i){
				CMqttMessage message = retained[i];
				message.SetRetain(true);
				message.SetQos(qMin(message.GetQos(), sub.qos));
				session.EnqueueMessage(message, retainedTickets[i]);
			}
		}
	}
	return codes;
}

void CMqttBroker::UnsubscribeClient(const CMqttClientInfo& info, CMqttSession& session, const QByteArrayList& filters)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	const auto it = m_dataPtr->clients.constFind(info.GetClientId());
	if(it == m_dataPtr->clients.cend() || it->session.get() != &session || !it->connection){
		return;
	}
	for(const auto& filter : filters){
		m_dataPtr->subscriptions.Unsubscribe(info.GetClientId(), filter);
		session.RemoveSubscription(filter);
	}
}

void CMqttBroker::DisconnectClient(CMqttConnection& connection, bool isGraceful)
{
	CMqttMessage will;
	CMqttClientInfo info;
	QByteArray willId;
	bool publishWill = false;
	bool isSubmitted = false;
	quint64 ticket = 0;
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		const auto id = connection.GetClientInfo().GetClientId();
		auto it = m_dataPtr->clients.find(id);
		if(it == m_dataPtr->clients.end() || it->connection != &connection){
			return;
		}
		info = it->info;
		willId = it->willId;
		// MQTT permits deferring shutdown Wills until restart. Compatibility
		// mode retains the original administrative Stop suppression policy.
		publishWill = (!m_dataPtr->stopping || m_dataPtr->config.isDurableStorageRequired) &&
			!isGraceful && it->session->HasWill();
		if(publishWill){
			will = it->session->GetWill();
			m_dataPtr->QueueWill(willId, info, will);
		}
		it->session->ClearWill();
		it->session->SetOnline(false);
		isSubmitted = m_dataPtr->SubmitConnection(*it->session, ticket, {}, {}, publishWill ? QByteArray() : willId);
		if(!isSubmitted){
			m_dataPtr->CloseOnPersistenceFailure();
			publishWill = false;
		}
		it->willId.clear();
		if(it->session->IsCleanSession()){
			m_dataPtr->subscriptions.RemoveClient(id);
			m_dataPtr->clients.erase(it);
		}
		else{
			it->connection = nullptr;
		}
	}
	if(!isSubmitted){
		return;
	}
	// The database write runs without the registry lock.
	if(!m_dataPtr->Await(ticket)){
		return;
	}
	if(!publishWill){
		QMutexLocker lock(&m_dataPtr->mutex);
		m_dataPtr->DiscardWill(willId);
		return;
	}
	if(!ProcessPendingWill(info, will, willId)){
		SendWarningMessage(0, QStringLiteral("MQTT disconnect Will delivery failed"));
	}
}

void CMqttBroker::CreateConnection(QTcpSocket* socketPtr)
{
	auto* connection = new CMqttConnection(socketPtr, *this);
	connection->SetLogPtr(GetLogPtr());
}

int CMqttBroker::GetConnectionCount() const
{
	QMutexLocker lock(&m_dataPtr->mutex);
	int count = 0;
	for(const auto& entry : m_dataPtr->clients){
		if(entry.connection){
			++count;
		}
	}
	return count;
}

QList<CMqttClientInfo> CMqttBroker::GetConnectedClients() const
{
	QMutexLocker lock(&m_dataPtr->mutex);
	QList<CMqttClientInfo> clients;
	for(const auto& entry : m_dataPtr->clients){
		if(entry.connection){
			clients.append(entry.info);
		}
	}
	return clients;
}

bool CMqttBroker::IsClientConnected(const QByteArray& clientId) const
{
	QMutexLocker lock(&m_dataPtr->mutex);
	const auto it = m_dataPtr->clients.constFind(clientId);
	return it != m_dataPtr->clients.cend() && it->connection;
}

int CMqttBroker::GetSessionCount() const
{
	QMutexLocker lock(&m_dataPtr->mutex);
	return static_cast<int>(m_dataPtr->clients.size());
}

bool CMqttBroker::IsCurrentConnection(const CMqttConnection& connection) const
{
	QMutexLocker lock(&m_dataPtr->mutex);
	const auto it = m_dataPtr->clients.constFind(connection.GetClientInfo().GetClientId());
	return !m_dataPtr->stopping && !m_dataPtr->persistenceFailed && it != m_dataPtr->clients.cend() && it->connection == &connection;
}

bool CMqttBroker::CheckpointSession(const CMqttConnection& connection)
{
	quint64 ticket = 0;
	{
		QMutexLocker lock(&m_dataPtr->mutex);
		const auto it = m_dataPtr->clients.constFind(connection.GetClientInfo().GetClientId());
		if(m_dataPtr->persistenceFailed || it == m_dataPtr->clients.cend() || it->connection != &connection) return false;
		if(!m_dataPtr->SubmitSave(*it->session, ticket)){
			m_dataPtr->CloseOnPersistenceFailure();
			return false;
		}
	}
	// The database write runs without the registry lock.
	return m_dataPtr->Await(ticket);
}


quint64 CMqttBroker::GetCommittedTicket() const
{
	return m_dataPtr->sequencer.GetCommittedTicket();
}

} // namespace imtmqtt
