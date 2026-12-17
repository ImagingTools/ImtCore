// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once
#include <QtCore/QMutex>
#include <icomp/CComponentBase.h>
#include <imtmqtt/IMqttSessionStore.h>

namespace imtmqtt
{
class CMqttMemorySessionStoreComp: public icomp::CComponentBase, virtual public IMqttSessionStore
{
public:
	using BaseClass = icomp::CComponentBase;
	I_BEGIN_COMPONENT(CMqttMemorySessionStoreComp);
		I_REGISTER_INTERFACE(IMqttSessionStore);
	I_END_COMPONENT;

	bool LoadSessions(QHash<QByteArray, QByteArray>& sessions) override;
	bool SaveSession(const QByteArray& clientId, const QByteArray& snapshot) override;
	bool SaveSessions(const QHash<QByteArray, QByteArray>& sessions) override;
	bool RemoveSession(const QByteArray& clientId) override;
	bool SupportsCrashRecovery() const override;
	bool LoadRecovery(QHash<QByteArray, QByteArray>& wills, qint64& heartbeat) override;
	bool CommitConnection(const ConnectionChange& change) override;
	bool SaveHeartbeat(qint64 heartbeat) override;
	bool RemoveWill(const QByteArray& willId) override;
private:
	QMutex m_mutex;
	QHash<QByteArray, QByteArray> m_sessions;
	QHash<QByteArray, QByteArray> m_wills;
	qint64 m_heartbeat = 0;
};
}
