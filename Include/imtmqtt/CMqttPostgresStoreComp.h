// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <memory>
#include <ilog/TLoggerCompWrap.h>
#include <imtmqtt/IMqttSessionStore.h>
#include <imtmqtt/IMqttRetainedStore.h>

namespace imtmqtt
{
// One broker per database/schema. Credentials come from environment/libpq.
// Apply Docs/Mqtt/Postgres/schema.sql before starting the broker.
class CMqttPostgresStoreComp: public ilog::CLoggerComponentBase,
	virtual public IMqttSessionStore, virtual public IMqttRetainedStore
{
public:
	using BaseClass = ilog::CLoggerComponentBase;
	I_BEGIN_COMPONENT(CMqttPostgresStoreComp);
		I_REGISTER_INTERFACE(IMqttSessionStore);
		I_REGISTER_INTERFACE(IMqttRetainedStore);
		I_ASSIGN(m_databaseAttrPtr, "Database", "PostgreSQL database", true, "postgres");
		I_ASSIGN(m_hostAttrPtr, "Host", "PostgreSQL host", true, "localhost");
		I_ASSIGN(m_portAttrPtr, "Port", "PostgreSQL port", true, 5432);
		I_ASSIGN(m_userAttrPtr, "User", "PostgreSQL role", true, "mqtt");
		I_ASSIGN(m_poolSizeAttrPtr, "PoolSize", "Number of dedicated PostgreSQL connection threads", true, 4);
	I_END_COMPONENT;

	CMqttPostgresStoreComp();
	~CMqttPostgresStoreComp() override;

	bool LoadSessions(QHash<QByteArray, QByteArray>& sessions) override;
	bool SaveSession(const QByteArray& clientId, const QByteArray& snapshot) override;
	bool SaveSessions(const QHash<QByteArray, QByteArray>& sessions) override;
	bool SupportsAtomicPublication() const override;
	bool CommitPublication(const QHash<QByteArray, QByteArray>& sessions, const CMqttMessage* retained, const QByteArray& removeWillId = {}, const QByteArray& completeIncomingId = {}) override;
	bool RemoveSession(const QByteArray& clientId) override;
	bool SupportsCrashRecovery() const override;
	bool LoadRecovery(QHash<QByteArray, QByteArray>& wills, qint64& heartbeat) override;
	bool CommitConnection(const ConnectionChange& change) override;
	// The whole batch in one transaction (group commit of the broker).
	bool CommitChanges(QList<Change>& changes) override;
	bool SaveHeartbeat(qint64 heartbeat) override;
	bool RemoveWill(const QByteArray& willId) override;
	bool SupportsDurableIncomingEvents() const override;
	bool BeginIncomingEvent(const QByteArray& clientId, quint16 packetId, const QByteArray& fingerprint, QByteArray& eventId) override;
	bool SetRetainedMessage(const CMqttMessage& message) override;
	QList<CMqttMessage> GetRetainedMessages(const QByteArray& filter) const override;
	int GetRetainedMessageCount() const override;
	bool TryGetRetainedMessages(const QByteArray& filter, QList<CMqttMessage>& messages) const override;
protected:
	void OnComponentCreated() override;
	void OnComponentDestroyed() override;
private:
	struct Data;
	std::unique_ptr<Data> m_dataPtr;
	I_ATTR(int, m_poolSizeAttrPtr);
	I_TEXTATTR(m_databaseAttrPtr);
	I_TEXTATTR(m_hostAttrPtr);
	I_ATTR(int, m_portAttrPtr);
	I_TEXTATTR(m_userAttrPtr);
};
}
