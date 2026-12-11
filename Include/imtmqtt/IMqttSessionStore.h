// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <istd/IPolymorphic.h>
#include <imtmqtt/CMqttMessage.h>

namespace imtmqtt
{

// Snapshots are versioned, opaque and contain no credentials.
// Calls must be synchronous and thread-safe; false means no successful commit.
class IMqttSessionStore: virtual public istd::IPolymorphic
{
public:
	virtual bool LoadSessions(QHash<QByteArray, QByteArray>& sessions) = 0;
	virtual bool SaveSession(const QByteArray& clientId, const QByteArray& snapshot) = 0;
	virtual bool RemoveSession(const QByteArray& clientId) = 0;

	// Legacy stores keep their existing behavior. Atomic stores override both
	// methods; the broker never assumes the default loop is a transaction.
	virtual bool SaveSessions(const QHash<QByteArray, QByteArray>& sessions)
	{
		for(auto it = sessions.cbegin(); it != sessions.cend(); ++it){
			if(!SaveSession(it.key(), it.value())) return false;
		}
		return true;
	}
	virtual bool SupportsAtomicPublication() const { return false; }
	virtual bool CommitPublication(const QHash<QByteArray, QByteArray>&, const CMqttMessage*, const QByteArray& = {}, const QByteArray& = {}) { return false; }

	// The snapshot is empty for a clean session (delete the durable session).
	// Will records have independent event identifiers so that reconnecting a
	// client never deletes a pending Will of its previous connection.
	struct ConnectionChange
	{
		QByteArray clientId;
		QByteArray snapshot;
		QByteArray willId;
		QByteArray willRecord;
		QByteArray removeWillId;
		bool resetIncoming = false;
	};
	virtual bool SupportsCrashRecovery() const { return false; }
	virtual bool LoadRecovery(QHash<QByteArray, QByteArray>&, qint64&) { return false; }
	virtual bool CommitConnection(const ConnectionChange&) { return false; }
	virtual bool SaveHeartbeat(qint64) { return false; }
	virtual bool RemoveWill(const QByteArray&) { return false; }

	// Reserve a stable delivery ID before calling an external idempotent sink.
	// Atomic publication removes this reservation together with the durable
	// QoS2 marker; a failed/ambiguous delivery keeps the reservation for retry.
	virtual bool SupportsDurableIncomingEvents() const { return false; }
	virtual bool BeginIncomingEvent(const QByteArray&, quint16, const QByteArray&, QByteArray&) { return false; }

	/**
		One durable change of the broker. The broker creates the changes in the order of its in-memory state
		(the commit ticket order) and commits them through CommitChanges() outside its registry lock.
	*/
	struct Change
	{
		enum Kind
		{
			// Session snapshots and an optional Will removal: SaveSessions() and RemoveWill().
			CK_SESSIONS,
			// Atomic publication: CommitPublication() with the snapshots, the retained message, the Will and the incoming event.
			CK_PUBLICATION,
			// CommitConnection() of a crash-recovery store.
			CK_CONNECTION,
			// RemoveSession() of clientId.
			CK_REMOVE_SESSION,
			// SaveHeartbeat() of heartbeatMs.
			CK_HEARTBEAT,
			// BeginIncomingEvent() of clientId, packetId and fingerprint; the result is eventId.
			CK_INCOMING_EVENT
		};

		Kind kind = CK_SESSIONS;
		QHash<QByteArray, QByteArray> sessions;
		bool hasRetained = false;
		CMqttMessage retained;
		QByteArray removeWillId;
		QByteArray completeIncomingId;
		ConnectionChange connection;
		QByteArray clientId;
		qint64 heartbeatMs = 0;
		quint16 packetId = 0;
		QByteArray fingerprint;

		/**
			Output of CK_INCOMING_EVENT: the reserved 16-byte event ID, or empty if the store refused the reservation
			(for example a conflicting fingerprint). A refused reservation does not fail the other changes.
		*/
		QByteArray eventId;
	};

	/**
		Commit the changes in their order. The changes of one call never depend on a result of the same call, except
		that a later change may complete an incoming event that an earlier one reserved.
		The default calls the single methods one after the other and is atomic only per method; a transactional store
		overrides it and commits all changes in one transaction (group commit).
		\return False if any change except a refused CK_INCOMING_EVENT was not committed. The broker then fails closed.
	*/
	virtual bool CommitChanges(QList<Change>& changes)
	{
		for(auto& change : changes){
			bool ok = true;
			switch(change.kind){
			case Change::CK_SESSIONS:
				ok = SaveSessions(change.sessions) && (change.removeWillId.isEmpty() || RemoveWill(change.removeWillId));
				break;
			case Change::CK_PUBLICATION:
				ok = CommitPublication(change.sessions, change.hasRetained ? &change.retained : nullptr,
							change.removeWillId, change.completeIncomingId);
				break;
			case Change::CK_CONNECTION:
				ok = CommitConnection(change.connection);
				break;
			case Change::CK_REMOVE_SESSION:
				ok = RemoveSession(change.clientId);
				break;
			case Change::CK_HEARTBEAT:
				ok = SaveHeartbeat(change.heartbeatMs);
				break;
			case Change::CK_INCOMING_EVENT:
				if(!BeginIncomingEvent(change.clientId, change.packetId, change.fingerprint, change.eventId) || change.eventId.size() != 16){
					change.eventId.clear();
				}
				break;
			}
			if(!ok) return false;
		}
		return true;
	}
};

}
