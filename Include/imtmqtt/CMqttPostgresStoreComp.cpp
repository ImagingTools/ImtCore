// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttPostgresStoreComp.h>
#include <imtmqtt/CMqttTopicFilter.h>
#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtCore/QVariant>
#include <QtCore/QWaitCondition>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <functional>
#include <vector>

namespace imtmqtt
{

namespace
{

// Prepared statements of the pool connection that runs on the current thread.
// QPSQL otherwise sends PREPARE and DEALLOCATE around every statement.
struct StatementCache
{
	QSqlDatabase* db = nullptr;
	QHash<QString, QSqlQuery> queries;
};
thread_local StatementCache* t_statementCache = nullptr;

// Returns the prepared statement of the current pool connection, or prepares
// the fallback query when no pool connection is active.
QSqlQuery* Statement(QSqlQuery& fallback, const QString& sql)
{
	StatementCache* cache = t_statementCache;
	if(cache == nullptr) return fallback.prepare(sql) ? &fallback : nullptr;
	auto it = cache->queries.find(sql);
	if(it == cache->queries.end()){
		QSqlQuery prepared(*cache->db);
		if(!prepared.prepare(sql)) return nullptr;
		it = cache->queries.emplace(sql, std::move(prepared));
	}
	return &it.value();
}

} // namespace

// Each QSqlDatabase is opened, used and destroyed exclusively in its own
// dedicated thread. A synchronous lease bounds the number of concurrent jobs.
struct CMqttPostgresStoreComp::Data
{
	struct Worker
	{
		QThread thread;
		QObject* context = nullptr;
		QSqlDatabase db;
		StatementCache statements;
		QString name;
		bool busy = false;
	};
	QMutex mutex;
	QWaitCondition available;
	std::vector<std::unique_ptr<Worker>> workers;
	bool stopping = true;
	QString database, host, user;
	int port = 5432;

	void Start(int count)
	{
		QMutexLocker lock(&mutex);
		for(int i = 0; i < count; ++i){
			auto worker = std::make_unique<Worker>();
			worker->context = new QObject;
			worker->context->moveToThread(&worker->thread);
			QObject::connect(&worker->thread, &QThread::finished, worker->context, &QObject::deleteLater);
			worker->thread.start();
			workers.push_back(std::move(worker));
		}
		stopping = false;
	}

	void Stop()
	{
		QMutexLocker lock(&mutex);
		stopping = true;
		available.wakeAll();
		for(auto& worker : workers){
			while(worker->busy) available.wait(&mutex);
		}
		for(auto& worker : workers){
			QMetaObject::invokeMethod(worker->context, [w = worker.get()](){
				w->statements.queries.clear();
				w->db.close();
				w->db = QSqlDatabase();
				if(!w->name.isEmpty()) QSqlDatabase::removeDatabase(w->name);
			}, Qt::BlockingQueuedConnection);
			worker->thread.quit();
			worker->thread.wait();
		}
		workers.clear();
	}

	bool Run(const std::function<bool(QSqlDatabase&)>& operation)
	{
		Worker* worker = nullptr;
		{
			QMutexLocker lock(&mutex);
			while(!stopping && !worker){
				for(auto& candidate : workers){
					if(!candidate->busy){ worker = candidate.get(); break; }
				}
				if(!worker) available.wait(&mutex);
			}
			if(stopping || !worker) return false;
			worker->busy = true;
		}
		bool result = false;
		const bool invoked = QMetaObject::invokeMethod(worker->context, [&](){
			if(worker->name.isEmpty()){
				worker->name = QUuid::createUuid().toString();
				worker->db = QSqlDatabase::addDatabase(QStringLiteral("QPSQL"), worker->name);
				worker->db.setDatabaseName(database);
				worker->db.setHostName(host);
				worker->db.setPort(port);
				worker->db.setUserName(user);
				worker->db.setConnectOptions(QStringLiteral("connect_timeout=5;sslmode=verify-full"));
			}
			if(!worker->db.isOpen()){
				if(!worker->db.open(user, qEnvironmentVariable("MQTT_PG_PASSWORD"))) return;
				QSqlQuery settings(worker->db);
				if(!settings.exec(QStringLiteral("SET statement_timeout TO 10000")) ||
					!settings.exec(QStringLiteral("SET lock_timeout TO 5000")) ||
					!settings.exec(QStringLiteral("SET idle_in_transaction_session_timeout TO 15000"))){
					worker->db.close();
					return;
				}
			}
			worker->statements.db = &worker->db;
			t_statementCache = &worker->statements;
			result = operation(worker->db);
			t_statementCache = nullptr;
			// An ambiguous failed COMMIT must not be retried automatically.
			if(!result){
				worker->statements.queries.clear();
				worker->db.close();
			}
		}, Qt::BlockingQueuedConnection);
		{
			QMutexLocker lock(&mutex);
			worker->busy = false;
			available.wakeAll();
		}
		return invoked && result;
	}
};

CMqttPostgresStoreComp::CMqttPostgresStoreComp(): m_dataPtr(std::make_unique<Data>()) {}
CMqttPostgresStoreComp::~CMqttPostgresStoreComp() { m_dataPtr->Stop(); }

void CMqttPostgresStoreComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();
	m_dataPtr->database = *m_databaseAttrPtr;
	m_dataPtr->host = *m_hostAttrPtr;
	m_dataPtr->user = *m_userAttrPtr;
	m_dataPtr->port = *m_portAttrPtr;
	m_dataPtr->Start(qBound(1, *m_poolSizeAttrPtr, 32));
}

void CMqttPostgresStoreComp::OnComponentDestroyed()
{
	m_dataPtr->Stop();
	BaseClass::OnComponentDestroyed();
}

static bool WriteSession(QSqlQuery& query, const QByteArray& clientId, const QByteArray& snapshot)
{
	QSqlQuery* const statement = Statement(query, QStringLiteral("INSERT INTO mqtt.sessions(client_id,snapshot) VALUES (?,?) ON CONFLICT(client_id_hash) DO UPDATE SET snapshot=EXCLUDED.snapshot WHERE mqtt.sessions.client_id=EXCLUDED.client_id"));
	if(statement == nullptr) return false;
	statement->addBindValue(clientId);
	statement->addBindValue(snapshot);
	return statement->exec() && statement->numRowsAffected() == 1;
}

static bool DeleteWill(QSqlQuery& query, const QByteArray& id)
{
	QSqlQuery* const statement = Statement(query, QStringLiteral("DELETE FROM mqtt.pending_wills WHERE event_id=?"));
	if(statement == nullptr) return false;
	statement->addBindValue(id);
	return statement->exec();
}

static bool DeleteSession(QSqlQuery& query, const QByteArray& id)
{
	QSqlQuery* const statement = Statement(query, QStringLiteral("DELETE FROM mqtt.sessions WHERE client_id_hash=sha256(CAST(? AS bytea)) AND client_id=?"));
	if(statement == nullptr) return false;
	statement->addBindValue(id);
	statement->addBindValue(id);
	return statement->exec();
}

static bool WriteRetained(QSqlQuery& query, const CMqttMessage& message)
{
	const bool remove = message.GetPayload().isEmpty();
	QSqlQuery* const statement = Statement(query, remove ?
		QStringLiteral("DELETE FROM mqtt.retained WHERE topic_hash=sha256(CAST(? AS bytea)) AND topic=?") :
		QStringLiteral("INSERT INTO mqtt.retained(topic,payload,qos) VALUES (?,?,?) ON CONFLICT(topic_hash) DO UPDATE SET payload=EXCLUDED.payload,qos=EXCLUDED.qos WHERE mqtt.retained.topic=EXCLUDED.topic"));
	if(statement == nullptr) return false;
	statement->addBindValue(message.GetTopic());
	if(remove){
		statement->addBindValue(message.GetTopic());
	}
	else{
		statement->addBindValue(message.GetPayload());
		statement->addBindValue(message.GetQos());
	}
	return statement->exec() && (remove || statement->numRowsAffected() == 1);
}

static bool CompleteIncoming(QSqlQuery& query, const QByteArray& eventId)
{
	QSqlQuery* const statement = Statement(query, QStringLiteral("DELETE FROM mqtt.incoming_events WHERE event_id=?"));
	if(statement == nullptr) return false;
	statement->addBindValue(eventId);
	return statement->exec() && statement->numRowsAffected() == 1;
}

static bool ResetIncoming(QSqlQuery& query, const QByteArray& clientId)
{
	QSqlQuery* const statement = Statement(query, QStringLiteral("DELETE FROM mqtt.incoming_events WHERE client_id_hash=sha256(CAST(? AS bytea)) AND client_id=?"));
	if(statement == nullptr) return false;
	statement->addBindValue(clientId);
	statement->addBindValue(clientId);
	return statement->exec();
}

static bool InsertWill(QSqlQuery& query, const QByteArray& willId, const QByteArray& record)
{
	QSqlQuery* const statement = Statement(query, QStringLiteral("INSERT INTO mqtt.pending_wills(event_id,record) VALUES (?,?)"));
	if(statement == nullptr) return false;
	statement->addBindValue(willId);
	statement->addBindValue(record);
	return statement->exec();
}

static bool WriteHeartbeat(QSqlQuery& query, qint64 heartbeat)
{
	QSqlQuery* const statement = Statement(query, QStringLiteral("INSERT INTO mqtt.broker_state(singleton,heartbeat_ms) VALUES (true,?) ON CONFLICT(singleton) DO UPDATE SET heartbeat_ms=EXCLUDED.heartbeat_ms"));
	if(statement == nullptr) return false;
	statement->addBindValue(heartbeat);
	return statement->exec();
}

// False only on an SQL error. A refused reservation (another fingerprint or client ID for the key) leaves eventId empty.
static bool ReserveIncoming(QSqlQuery& query, const QByteArray& clientId, quint16 packetId, const QByteArray& fingerprint, QByteArray& eventId)
{
	eventId.clear();
	QSqlQuery* const statement = Statement(query, QStringLiteral("INSERT INTO mqtt.incoming_events(client_id,packet_id,fingerprint,event_id) VALUES (?,?,?,?) "
		"ON CONFLICT(client_id_hash,packet_id) DO UPDATE SET fingerprint=mqtt.incoming_events.fingerprint "
		"WHERE mqtt.incoming_events.client_id=EXCLUDED.client_id AND mqtt.incoming_events.fingerprint=EXCLUDED.fingerprint RETURNING event_id"));
	if(statement == nullptr) return false;
	statement->addBindValue(clientId);
	statement->addBindValue(int(packetId));
	statement->addBindValue(fingerprint);
	statement->addBindValue(QUuid::createUuid().toRfc4122());
	if(!statement->exec()) return false;
	if(statement->next()){
		const QByteArray reserved = statement->value(0).toByteArray();
		if(reserved.size() == 16) eventId = reserved;
	}
	return true;
}

static bool HasWork(const IMqttSessionStore::Change& change)
{
	using Change = IMqttSessionStore::Change;
	if(change.kind == Change::CK_SESSIONS || change.kind == Change::CK_PUBLICATION){
		return !change.sessions.isEmpty() || change.hasRetained || !change.removeWillId.isEmpty() || !change.completeIncomingId.isEmpty();
	}
	return true;
}

// Applies the changes in their order in one transaction, skipping writes that a later write of the same batch replaces:
// - a retained topic and the heartbeat are written only by their last change;
// - a session snapshot is skipped if a later change writes the snapshot of the same session and no change in between
//   deletes the session or reserves an incoming event of it: mqtt.incoming_events references mqtt.sessions, and its
//   rows are deleted with the session.
static bool ApplyChanges(QSqlDatabase& db, QList<IMqttSessionStore::Change>& changes)
{
	using Change = IMqttSessionStore::Change;
	QHash<QByteArray, int> lastRetained;
	int lastHeartbeat = -1;
	std::vector<QSet<QByteArray>> skippedSessions(changes.size());
	{
		// Sessions whose snapshot a later change writes, with nothing in between that depends on the row.
		QSet<QByteArray> superseded;
		auto write = [&](int i, const QByteArray& clientId){
			if(superseded.contains(clientId)) skippedSessions[i].insert(clientId);
			else superseded.insert(clientId);
		};
		for(int i = int(changes.size()) - 1; i >= 0; --i){
			const Change& change = changes[i];
			switch(change.kind){
			case Change::CK_SESSIONS:
			case Change::CK_PUBLICATION:
				for(auto it = change.sessions.cbegin(); it != change.sessions.cend(); ++it) write(i, it.key());
				if(change.hasRetained && !lastRetained.contains(change.retained.GetTopic())) lastRetained.insert(change.retained.GetTopic(), i);
				break;
			case Change::CK_CONNECTION:
				if(change.connection.snapshot.isEmpty()) superseded.remove(change.connection.clientId);
				else write(i, change.connection.clientId);
				break;
			case Change::CK_REMOVE_SESSION:
			case Change::CK_INCOMING_EVENT:
				superseded.remove(change.clientId);
				break;
			case Change::CK_HEARTBEAT:
				if(lastHeartbeat < 0) lastHeartbeat = i;
				break;
			}
		}
	}
	if(!db.transaction()) return false;
	bool ok = true;
	{
		QSqlQuery query(db);
		for(int i = 0; ok && i < changes.size(); ++i){
			Change& change = changes[i];
			switch(change.kind){
			case Change::CK_SESSIONS:
			case Change::CK_PUBLICATION:
				if(change.hasRetained && lastRetained.value(change.retained.GetTopic()) == i) ok = WriteRetained(query, change.retained);
				for(auto it = change.sessions.cbegin(); ok && it != change.sessions.cend(); ++it){
					if(!skippedSessions[i].contains(it.key())) ok = WriteSession(query, it.key(), it.value());
				}
				if(ok && !change.removeWillId.isEmpty()) ok = DeleteWill(query, change.removeWillId);
				if(ok && !change.completeIncomingId.isEmpty()) ok = CompleteIncoming(query, change.completeIncomingId);
				break;
			case Change::CK_CONNECTION: {
				const auto& connection = change.connection;
				if(connection.snapshot.isEmpty()) ok = DeleteSession(query, connection.clientId);
				else if(!skippedSessions[i].contains(connection.clientId)) ok = WriteSession(query, connection.clientId, connection.snapshot);
				if(ok && connection.resetIncoming && !connection.snapshot.isEmpty()) ok = ResetIncoming(query, connection.clientId);
				if(ok && !connection.removeWillId.isEmpty()) ok = DeleteWill(query, connection.removeWillId);
				if(ok && !connection.willId.isEmpty()) ok = InsertWill(query, connection.willId, connection.willRecord);
				break;
			}
			case Change::CK_REMOVE_SESSION:
				ok = DeleteSession(query, change.clientId);
				break;
			case Change::CK_HEARTBEAT:
				if(i == lastHeartbeat) ok = WriteHeartbeat(query, change.heartbeatMs);
				break;
			case Change::CK_INCOMING_EVENT:
				if(change.clientId.isEmpty() || change.packetId == 0 || change.fingerprint.size() != 32){
					change.eventId.clear();
				}
				else{
					ok = ReserveIncoming(query, change.clientId, change.packetId, change.fingerprint, change.eventId);
				}
				break;
			}
		}
	}
	if(ok && db.commit()) return true;
	db.rollback();
	// Nothing of the batch is reserved.
	for(auto& change : changes) change.eventId.clear();
	return false;
}

bool CMqttPostgresStoreComp::LoadSessions(QHash<QByteArray, QByteArray>& sessions)
{
	QHash<QByteArray, QByteArray> loaded;
	if(!m_dataPtr->Run([&](QSqlDatabase& db){
		QSqlQuery query(db);
		query.setForwardOnly(true);
		if(!query.exec(QStringLiteral("SELECT client_id,snapshot FROM mqtt.sessions"))) return false;
		while(query.next()) loaded.insert(query.value(0).toByteArray(), query.value(1).toByteArray());
		return !query.lastError().isValid();
	})) return false;
	sessions.swap(loaded);
	return true;
}

bool CMqttPostgresStoreComp::SaveSession(const QByteArray& clientId, const QByteArray& snapshot)
{
	return SaveSessions({{clientId, snapshot}});
}

bool CMqttPostgresStoreComp::SaveSessions(const QHash<QByteArray, QByteArray>& sessions)
{
	return CommitPublication(sessions, nullptr);
}

bool CMqttPostgresStoreComp::SupportsAtomicPublication() const { return true; }

bool CMqttPostgresStoreComp::CommitPublication(const QHash<QByteArray, QByteArray>& sessions, const CMqttMessage* retained, const QByteArray& removeWillId, const QByteArray& completeIncomingId)
{
	QList<Change> changes(1);
	Change& change = changes.first();
	change.kind = Change::CK_PUBLICATION;
	change.sessions = sessions;
	change.hasRetained = retained != nullptr;
	if(retained) change.retained = *retained;
	change.removeWillId = removeWillId;
	change.completeIncomingId = completeIncomingId;
	return CommitChanges(changes);
}

bool CMqttPostgresStoreComp::CommitChanges(QList<Change>& changes)
{
	bool hasWork = false;
	for(const auto& change : changes){
		if(change.kind == Change::CK_CONNECTION &&
					(change.connection.clientId.isEmpty() || change.connection.willId.isEmpty() != change.connection.willRecord.isEmpty())){
			return false;
		}
		hasWork = hasWork || HasWork(change);
	}
	if(!hasWork) return true;
	return m_dataPtr->Run([&](QSqlDatabase& db){ return ApplyChanges(db, changes); });
}

bool CMqttPostgresStoreComp::RemoveSession(const QByteArray& clientId)
{
	return m_dataPtr->Run([&](QSqlDatabase& db){
		QSqlQuery query(db);
		return DeleteSession(query, clientId);
	});
}

bool CMqttPostgresStoreComp::SupportsCrashRecovery() const { return true; }

bool CMqttPostgresStoreComp::LoadRecovery(QHash<QByteArray, QByteArray>& wills, qint64& heartbeat)
{
	QHash<QByteArray, QByteArray> loaded;
	qint64 last = 0;
	if(!m_dataPtr->Run([&](QSqlDatabase& db){
		QSqlQuery query(db);
		if(!query.exec(QStringLiteral("SELECT heartbeat_ms FROM mqtt.broker_state WHERE singleton=true"))) return false;
		if(query.next()) last = query.value(0).toLongLong();
		if(query.lastError().isValid()) return false;
		if(!query.exec(QStringLiteral("SELECT event_id,record FROM mqtt.pending_wills"))) return false;
		while(query.next()) loaded.insert(query.value(0).toByteArray(), query.value(1).toByteArray());
		return !query.lastError().isValid();
	})) return false;
	wills.swap(loaded);
	heartbeat = last;
	return true;
}

bool CMqttPostgresStoreComp::CommitConnection(const ConnectionChange& change)
{
	QList<Change> changes(1);
	changes.first().kind = Change::CK_CONNECTION;
	changes.first().connection = change;
	return CommitChanges(changes);
}

bool CMqttPostgresStoreComp::SaveHeartbeat(qint64 heartbeat)
{
	return m_dataPtr->Run([&](QSqlDatabase& db){
		QSqlQuery query(db);
		return WriteHeartbeat(query, heartbeat);
	});
}

bool CMqttPostgresStoreComp::RemoveWill(const QByteArray& willId)
{
	return CommitPublication({}, nullptr, willId);
}

bool CMqttPostgresStoreComp::SupportsDurableIncomingEvents() const { return true; }

bool CMqttPostgresStoreComp::BeginIncomingEvent(const QByteArray& clientId, quint16 packetId,
		const QByteArray& fingerprint, QByteArray& eventId)
{
	if(clientId.isEmpty() || packetId == 0 || fingerprint.size() != 32) return false;
	QByteArray reserved;
	if(!m_dataPtr->Run([&](QSqlDatabase& db){
		QSqlQuery query(db);
		return ReserveIncoming(query, clientId, packetId, fingerprint, reserved) && reserved.size() == 16;
	})) return false;
	eventId = reserved;
	return true;
}

bool CMqttPostgresStoreComp::SetRetainedMessage(const CMqttMessage& message)
{
	return CommitPublication({}, &message);
}

QList<CMqttMessage> CMqttPostgresStoreComp::GetRetainedMessages(const QByteArray& filter) const
{
	QList<CMqttMessage> messages;
	TryGetRetainedMessages(filter, messages);
	return messages;
}

bool CMqttPostgresStoreComp::TryGetRetainedMessages(const QByteArray& filter, QList<CMqttMessage>& messages) const
{
	QList<CMqttMessage> loaded;
	if(!m_dataPtr->Run([&](QSqlDatabase& db){
		QSqlQuery query(db);
		query.setForwardOnly(true);
		if(!query.exec(QStringLiteral("SELECT topic,payload,qos FROM mqtt.retained"))) return false;
		while(query.next()){
			const auto topic = query.value(0).toByteArray();
			if(CMqttTopicFilter::IsMatch(filter, topic)) loaded.append(CMqttMessage(topic, query.value(1).toByteArray(), query.value(2).toInt(), true));
		}
		return !query.lastError().isValid();
	})) return false;
	messages.swap(loaded);
	return true;
}

int CMqttPostgresStoreComp::GetRetainedMessageCount() const
{
	int count = 0;
	m_dataPtr->Run([&](QSqlDatabase& db){
		QSqlQuery query(db);
		if(!query.exec(QStringLiteral("SELECT count(*) FROM mqtt.retained")) || !query.next()) return false;
		count = query.value(0).toInt();
		return true;
	});
	return count;
}
}
