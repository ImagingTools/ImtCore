// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttMemorySessionStoreComp.h>

namespace imtmqtt
{
bool CMqttMemorySessionStoreComp::LoadSessions(QHash<QByteArray, QByteArray>& sessions)
{
	QMutexLocker lock(&m_mutex);
	sessions = m_sessions;
	return true;
}

bool CMqttMemorySessionStoreComp::SaveSession(const QByteArray& clientId, const QByteArray& snapshot)
{
	QMutexLocker lock(&m_mutex);
	m_sessions.insert(clientId, snapshot);
	return true;
}

bool CMqttMemorySessionStoreComp::SaveSessions(const QHash<QByteArray, QByteArray>& sessions)
{
	QMutexLocker lock(&m_mutex);
	for(auto it = sessions.cbegin(); it != sessions.cend(); ++it){
		if(it.key().isEmpty() || it.value().isEmpty()) return false;
	}
	for(auto it = sessions.cbegin(); it != sessions.cend(); ++it){
		m_sessions.insert(it.key(), it.value());
	}
	return true;
}

bool CMqttMemorySessionStoreComp::RemoveSession(const QByteArray& clientId)
{
	QMutexLocker lock(&m_mutex);
	m_sessions.remove(clientId);
	return true;
}
bool CMqttMemorySessionStoreComp::SupportsCrashRecovery() const { return true; }

bool CMqttMemorySessionStoreComp::LoadRecovery(QHash<QByteArray, QByteArray>& wills, qint64& heartbeat)
{
	QMutexLocker lock(&m_mutex);
	wills = m_wills;
	heartbeat = m_heartbeat;
	return true;
}

bool CMqttMemorySessionStoreComp::CommitConnection(const ConnectionChange& change)
{
	if(change.clientId.isEmpty() || change.willId.isEmpty() != change.willRecord.isEmpty()) return false;
	QMutexLocker lock(&m_mutex);
	if(change.snapshot.isEmpty()) m_sessions.remove(change.clientId);
	else m_sessions.insert(change.clientId, change.snapshot);
	if(!change.removeWillId.isEmpty()) m_wills.remove(change.removeWillId);
	if(!change.willId.isEmpty()) m_wills.insert(change.willId, change.willRecord);
	return true;
}

bool CMqttMemorySessionStoreComp::SaveHeartbeat(qint64 heartbeat)
{
	QMutexLocker lock(&m_mutex);
	m_heartbeat = heartbeat;
	return true;
}

bool CMqttMemorySessionStoreComp::RemoveWill(const QByteArray& willId)
{
	QMutexLocker lock(&m_mutex);
	m_wills.remove(willId);
	return true;
}
}
