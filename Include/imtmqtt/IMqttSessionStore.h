// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QHash>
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
};

}
