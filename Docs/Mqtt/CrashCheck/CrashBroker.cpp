// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
// Test-only subprocess: a real broker and a transactionally idempotent demo sink.
#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QThread>
#include <QtCore/QUuid>
#include <QtCore/QVariant>
#include <memory>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <icomp/TSimComponentWrap.h>
#include <imtmqtt/CMqttBroker.h>
#include <imtmqtt/CMqttPostgresStoreComp.h>
#include <imtmqtt/IMqttIdempotentMessageSink.h>
#include <cstdio>

using namespace imtmqtt;

// A fresh connection is created and removed in the calling worker thread.
class CCrashCheckDatabase
{
public:
    CCrashCheckDatabase(): name(QUuid::createUuid().toString()), db(QSqlDatabase::addDatabase("QPSQL", name))
    {
        db.setDatabaseName(qEnvironmentVariable("MQTT_PG_DATABASE"));
        db.setHostName(qEnvironmentVariable("MQTT_PG_HOST"));
        db.setPort(qEnvironmentVariableIntValue("MQTT_PG_PORT"));
        db.setUserName(qEnvironmentVariable("MQTT_PG_USER"));
        db.setConnectOptions("connect_timeout=5;sslmode=verify-full");
    }
    ~CCrashCheckDatabase()
    {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    }
    bool Open() { return db.open(db.userName(), qEnvironmentVariable("MQTT_PG_PASSWORD")); }
    const QString name;
    QSqlDatabase db;
};

// Pause only after an actual successful database commit. The adapter exposes
// both interfaces on the same object, preserving the broker's atomic-store check.
class CCrashCheckStore: public IMqttSessionStore, public IMqttRetainedStore
{
public:
    explicit CCrashCheckStore(CMqttPostgresStoreComp& store): m_store(store) {}
    bool LoadSessions(QHash<QByteArray, QByteArray>& values) override { return m_store.LoadSessions(values); }
    bool SaveSession(const QByteArray& id, const QByteArray& value) override { return m_store.SaveSession(id, value); }
    bool SaveSessions(const QHash<QByteArray, QByteArray>& values) override { return m_store.SaveSessions(values); }
    bool RemoveSession(const QByteArray& id) override { return m_store.RemoveSession(id); }
    bool SupportsAtomicPublication() const override { return m_store.SupportsAtomicPublication(); }
    bool SupportsCrashRecovery() const override { return m_store.SupportsCrashRecovery(); }
    bool SupportsDurableIncomingEvents() const override { return m_store.SupportsDurableIncomingEvents(); }
    bool LoadRecovery(QHash<QByteArray, QByteArray>& wills, qint64& heartbeat) override { return m_store.LoadRecovery(wills, heartbeat); }
    bool SaveHeartbeat(qint64 heartbeat) override { return m_store.SaveHeartbeat(heartbeat); }
    bool RemoveWill(const QByteArray& id) override { return m_store.RemoveWill(id); }
    bool BeginIncomingEvent(const QByteArray& id, quint16 packetId, const QByteArray& fingerprint, QByteArray& eventId) override
    { return m_store.BeginIncomingEvent(id, packetId, fingerprint, eventId); }
    bool SetRetainedMessage(const CMqttMessage& message) override { return m_store.SetRetainedMessage(message); }
    QList<CMqttMessage> GetRetainedMessages(const QByteArray& filter) const override { return m_store.GetRetainedMessages(filter); }
    bool TryGetRetainedMessages(const QByteArray& filter, QList<CMqttMessage>& values) const override
    { return m_store.TryGetRetainedMessages(filter, values); }
    int GetRetainedMessageCount() const override { return m_store.GetRetainedMessageCount(); }
    bool CommitConnection(const ConnectionChange& change) override
    {
        if(!m_store.CommitConnection(change)) return false;
        if(!change.snapshot.isEmpty() && change.clientId == qgetenv("MQTT_CRASHCHECK_PAUSE_CONNECT_ID")) Pause("CONNECT_COMMITTED");
        return true;
    }
    bool CommitPublication(const QHash<QByteArray, QByteArray>& values, const CMqttMessage* retained,
                           const QByteArray& willId, const QByteArray& incomingId) override
    {
        if(!m_store.CommitPublication(values, retained, willId, incomingId)) return false;
        if(retained && retained->GetTopic() == qgetenv("MQTT_CRASHCHECK_PAUSE_PUBLICATION_TOPIC")) Pause("PUBLICATION_COMMITTED");
        // Simulate an ambiguous return from the DB API after a successful
        // commit. This is not a real libpq connection drop.
        if(retained && retained->GetTopic() == qgetenv("MQTT_CRASHCHECK_FAIL_AFTER_PUBLICATION")) return false;
        return true;
    }
    // The broker commits through this group commit; the barriers above apply to the changes of the batch.
    bool CommitChanges(QList<Change>& changes) override
    {
        if(!m_store.CommitChanges(changes)) return false;
        bool failAfterCommit = false;
        for(const auto& change : changes){
            if(change.kind == Change::CK_CONNECTION && !change.connection.snapshot.isEmpty() &&
               change.connection.clientId == qgetenv("MQTT_CRASHCHECK_PAUSE_CONNECT_ID")) Pause("CONNECT_COMMITTED");
            if(change.kind == Change::CK_PUBLICATION && change.hasRetained){
                const auto topic = change.retained.GetTopic();
                if(topic == qgetenv("MQTT_CRASHCHECK_PAUSE_PUBLICATION_TOPIC")) Pause("PUBLICATION_COMMITTED");
                if(topic == qgetenv("MQTT_CRASHCHECK_FAIL_AFTER_PUBLICATION")) failAfterCommit = true;
            }
        }
        return !failAfterCommit;
    }
private:
    static void Pause(const char* marker)
    {
        std::puts(marker);
        std::fflush(stdout);
        for(;;) QThread::msleep(1000);
    }
    CMqttPostgresStoreComp& m_store;
};

class CCrashCheckSink: public IMqttIdempotentMessageSink
{
public:
    SinkResult ProcessMessage(const CMqttClientInfo&, const CMqttMessage&) const override
    {
        // Tests deliberately send only durable QoS2 or journaled Wills.
        return SR_FAILED;
    }
    SinkResult ProcessMessageOnce(const QByteArray& id, const CMqttClientInfo&, const CMqttMessage& message) const override
    {
        // Load measurement only: keep one connection per worker thread, so that the measurement is not dominated
        // by a new database connection per message (a new server process on Windows).
        static const bool reuse = qgetenv("MQTT_CRASHCHECK_REUSE_SINK") == "YES";
        if(!reuse){
            CCrashCheckDatabase conn;
            return Process(conn, id, message);
        }
        thread_local std::unique_ptr<CCrashCheckDatabase> cached;
        if(!cached) cached = std::make_unique<CCrashCheckDatabase>();
        const SinkResult result = Process(*cached, id, message);
        if(result == SR_FAILED) cached.reset();
        return result;
    }
private:
    static SinkResult Process(CCrashCheckDatabase& conn, const QByteArray& id, const CMqttMessage& message)
    {
        if(id.size() != 16 || (!conn.db.isOpen() && !conn.Open()) || !conn.db.transaction()) return SR_FAILED;
        QSqlQuery query(conn.db);
        if(!query.prepare("INSERT INTO mqtt_crashcheck.receipts(event_id, topic, payload) VALUES (?,?,?) ON CONFLICT(event_id) DO NOTHING RETURNING event_id")) return SR_FAILED;
        query.addBindValue(id);
        query.addBindValue(message.GetTopic());
        query.addBindValue(message.GetPayload());
        if(!query.exec()){ conn.db.rollback(); return SR_FAILED; }
        const bool inserted = query.next();
        query.finish();
        if(inserted){
            // Deliberately separate business table: receipt and effect share a transaction.
            if(!query.prepare("INSERT INTO mqtt_crashcheck.effects(topic,payload) VALUES (?,?)")) return SR_FAILED;
            query.addBindValue(message.GetTopic());
            query.addBindValue(message.GetPayload());
            if(!query.exec()){ conn.db.rollback(); return SR_FAILED; }
        }
        else{
            // A stable event key must not be reused for a different message.
            if(!query.prepare("SELECT topic,payload FROM mqtt_crashcheck.receipts WHERE event_id=?")) return SR_FAILED;
            query.addBindValue(id);
            if(!query.exec() || !query.next() || query.value(0).toByteArray() != message.GetTopic() || query.value(1).toByteArray() != message.GetPayload()){
                conn.db.rollback(); return SR_FAILED;
            }
            query.finish();
        }
        if(!conn.db.commit()) return SR_FAILED;
        // Signal only after the external commit, before returning to the broker.
        // A separate driver SIGKILLs/TerminateProcesses this process here.
        if(inserted && message.GetTopic() == qgetenv("MQTT_CRASHCHECK_PAUSE_TOPIC")){
            std::puts("SINK_COMMITTED");
            std::fflush(stdout);
            // NetworkFaultCheck resumes this exact commit barrier after cutting
            // the PostgreSQL transport. The original process-kill tests still
            // block indefinitely and terminate the process externally.
            if(qgetenv("MQTT_CRASHCHECK_RESUME_SINK") == "1"){
                if(std::getchar() != '\n') return SR_FAILED;
            }
            else{
                for(;;) QThread::msleep(1000);
            }
        }
        return SR_ACCEPTED;
    }
};

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    if(qgetenv("MQTT_CRASHCHECK_ISOLATED") != "YES") return 2;
    if(app.arguments().size() == 2 && app.arguments().at(1) == "--identity"){
        CCrashCheckDatabase conn;
        if(!conn.Open()) return 3;
        QSqlQuery query(conn.db);
        if(!query.exec("SELECT current_setting('data_directory'), host(inet_server_addr()), inet_server_port(), current_database(), system_identifier::text FROM pg_control_system()") || !query.next()) return 4;
        QJsonObject identity;
        identity.insert("data_directory", query.value(0).toString());
        identity.insert("address", query.value(1).toString());
        identity.insert("port", query.value(2).toInt());
        identity.insert("database", query.value(3).toString());
        identity.insert("system_identifier", query.value(4).toString());
        const auto json = QJsonDocument(identity).toJson(QJsonDocument::Compact);
        std::puts(json.constData());
        return 0;
    }
    if(app.arguments().size() == 2 && app.arguments().at(1) == "--counts"){
        CCrashCheckDatabase conn;
        if(!conn.Open()) return 3;
        QSqlQuery query(conn.db);
        if(!query.exec("SELECT (SELECT count(*) FROM mqtt.sessions), (SELECT count(*) FROM mqtt.retained), (SELECT count(*) FROM mqtt.pending_wills), (SELECT count(*) FROM mqtt.incoming_events), (SELECT count(*) FROM mqtt_crashcheck.receipts), (SELECT count(*) FROM mqtt_crashcheck.effects)") || !query.next()) return 4;
        for(int i = 0; i < 6; ++i) std::printf("%s%lld", i ? " " : "", static_cast<long long>(query.value(i).toLongLong()));
        std::puts("");
        return 0;
    }
    icomp::TSimComponentWrap<CMqttPostgresStoreComp> store;
    if(!store.SetStringAttr("Database", qEnvironmentVariable("MQTT_PG_DATABASE")) ||
       !store.SetStringAttr("Host", qEnvironmentVariable("MQTT_PG_HOST")) ||
       !store.SetIntAttr("Port", qEnvironmentVariableIntValue("MQTT_PG_PORT")) ||
       !store.SetStringAttr("User", qEnvironmentVariable("MQTT_PG_USER"))) return 5;
    store.InitComponent();
    CCrashCheckStore checkpointStore(store);
    CCrashCheckSink sink;
    CMqttBrokerConfig config;
    config.isAnonymousAllowed = true;
    config.isAckAfterSink = true;
    config.threadCount = 2;
    bool validExpiry = false;
    const int expiry = qEnvironmentVariableIntValue("MQTT_CRASHCHECK_EXPIRY", &validExpiry);
    config.sessionExpirySec = validExpiry ? expiry : 0;
    config.isDurableStorageRequired = qgetenv("MQTT_CRASHCHECK_DURABLE") == "1";
    CMqttBroker broker(config);
    broker.SetSessionStore(&checkpointStore);
    broker.SetRetainedStore(&checkpointStore);
    broker.SetMessageSink(&sink);
    if(!broker.Start(QHostAddress::LocalHost, 0, QSslConfiguration())) return 6;
    std::printf("READY %u\n", static_cast<unsigned>(broker.GetListeningPort()));
    std::fflush(stdout);
    return app.exec();
}
