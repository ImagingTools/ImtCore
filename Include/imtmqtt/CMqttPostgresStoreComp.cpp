// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttPostgresStoreComp.h>
#include <imtmqtt/CMqttTopicFilter.h>
#include <QtCore/QHash>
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
	if(sessions.isEmpty() && !retained && removeWillId.isEmpty() && completeIncomingId.isEmpty()) return true;
	return m_dataPtr->Run([&](QSqlDatabase& db){
		if(!db.transaction()) return false;
		bool ok = true;
		{
			QSqlQuery query(db);
			if(retained) ok = WriteRetained(query, *retained);
			for(auto it = sessions.cbegin(); ok && it != sessions.cend(); ++it) ok = WriteSession(query, it.key(), it.value());
			if(ok && !removeWillId.isEmpty()) ok = DeleteWill(query, removeWillId);
			if(ok && !completeIncomingId.isEmpty()){
				QSqlQuery* const statement = Statement(query, QStringLiteral("DELETE FROM mqtt.incoming_events WHERE event_id=?"));
				ok = statement != nullptr;
				if(ok){
					statement->addBindValue(completeIncomingId);
					ok = statement->exec() && statement->numRowsAffected() == 1;
				}
			}
		}
		if(ok && db.commit()) return true;
		db.rollback();
		return false;
	});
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
	if(change.clientId.isEmpty() || change.willId.isEmpty() != change.willRecord.isEmpty()) return false;
	return m_dataPtr->Run([&](QSqlDatabase& db){
		if(!db.transaction()) return false;
		bool ok;
		{
			QSqlQuery query(db);
			ok = change.snapshot.isEmpty() ? DeleteSession(query, change.clientId) : WriteSession(query, change.clientId, change.snapshot);
			if(ok && change.resetIncoming && !change.snapshot.isEmpty()){
				QSqlQuery* const statement = Statement(query, QStringLiteral("DELETE FROM mqtt.incoming_events WHERE client_id_hash=sha256(CAST(? AS bytea)) AND client_id=?"));
				ok = statement != nullptr;
				if(ok){
					statement->addBindValue(change.clientId);
					statement->addBindValue(change.clientId);
					ok = statement->exec();
				}
			}
			if(ok && !change.removeWillId.isEmpty()) ok = DeleteWill(query, change.removeWillId);
			if(ok && !change.willId.isEmpty()){
				QSqlQuery* const statement = Statement(query, QStringLiteral("INSERT INTO mqtt.pending_wills(event_id,record) VALUES (?,?)"));
				ok = statement != nullptr;
				if(ok){
					statement->addBindValue(change.willId);
					statement->addBindValue(change.willRecord);
					ok = statement->exec();
				}
			}
		}
		if(ok && db.commit()) return true;
		db.rollback();
		return false;
	});
}

bool CMqttPostgresStoreComp::SaveHeartbeat(qint64 heartbeat)
{
	return m_dataPtr->Run([&](QSqlDatabase& db){
		QSqlQuery query(db);
		QSqlQuery* const statement = Statement(query, QStringLiteral("INSERT INTO mqtt.broker_state(singleton,heartbeat_ms) VALUES (true,?) ON CONFLICT(singleton) DO UPDATE SET heartbeat_ms=EXCLUDED.heartbeat_ms"));
		if(statement == nullptr) return false;
		statement->addBindValue(heartbeat);
		return statement->exec();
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
		QSqlQuery* const statement = Statement(query, QStringLiteral("INSERT INTO mqtt.incoming_events(client_id,packet_id,fingerprint,event_id) VALUES (?,?,?,?) "
			"ON CONFLICT(client_id_hash,packet_id) DO UPDATE SET fingerprint=mqtt.incoming_events.fingerprint "
			"WHERE mqtt.incoming_events.client_id=EXCLUDED.client_id AND mqtt.incoming_events.fingerprint=EXCLUDED.fingerprint RETURNING event_id"));
		if(statement == nullptr) return false;
		statement->addBindValue(clientId);
		statement->addBindValue(int(packetId));
		statement->addBindValue(fingerprint);
		statement->addBindValue(QUuid::createUuid().toRfc4122());
		if(!statement->exec() || !statement->next()) return false;
		reserved = statement->value(0).toByteArray();
		return reserved.size() == 16;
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
