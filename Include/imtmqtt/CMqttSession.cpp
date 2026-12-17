// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttSession.h>

#include <QtCore/QDateTime>
#include <QtCore/QDataStream>
#include <QtCore/QIODevice>
#include <imtmqtt/CMqttTopicFilter.h>
#include <imtmqtt/CMqttWireTools.h>
#include <QtCore/QQueue>
#include <algorithm>
#include <list>

namespace imtmqtt
{

struct CMqttSession::Data
{
	struct Inflight
	{
		OutgoingMessage outgoing;
		bool released = false;
		std::list<quint16>::iterator order;
	};
	struct Queued
	{
		CMqttMessage message;
		// Commit ticket of the change that queued the message; 0 if it does not wait for a commit.
		quint64 ticket = 0;
	};
	bool online = false;
	qint64 offlineSince = QDateTime::currentMSecsSinceEpoch();
	QHash<QByteArray, int> subscriptions;
	bool hasWill = false;
	CMqttMessage will;
	int maxInflight = 1;
	int maxQueued = 1;
	quint16 nextId = 1;
	QQueue<Queued> queue;
	QHash<quint16, Inflight> inflight;
	std::list<quint16> sendingOrder;
	std::list<quint16> releaseOrder;
	QSet<quint16> incoming;

	quint16 AllocateId()
	{
		if(inflight.size() >= 65535){
			return 0;
		}
		for(int i = 0; i < 65535; ++i){
			const quint16 id = nextId;
			nextId = id == 65535 ? quint16(1) : static_cast<quint16>(id + 1);
			if(!inflight.contains(id)){
				return id;
			}
		}
		return 0;
	}
};

CMqttSession::CMqttSession(const QByteArray& clientId, bool isCleanSession, int maxInflightMessages, int maxQueuedMessages)
	: m_clientId(clientId), m_isCleanSession(isCleanSession), m_dataPtr(std::make_unique<Data>())
{
	m_dataPtr->maxInflight = std::max(1, maxInflightMessages);
	m_dataPtr->maxQueued = std::max(1, maxQueuedMessages);
}

CMqttSession::~CMqttSession() = default;

const QByteArray& CMqttSession::GetClientId() const { return m_clientId; }
bool CMqttSession::IsCleanSession() const { return m_isCleanSession; }

bool CMqttSession::IsOnline() const
{
	QMutexLocker locker(&m_mutex);
	return m_dataPtr->online;
}

void CMqttSession::SetOnline(bool isOnline)
{
	QMutexLocker locker(&m_mutex);
	m_dataPtr->online = isOnline;
	m_dataPtr->offlineSince = isOnline ? 0 : QDateTime::currentMSecsSinceEpoch();
	if(!isOnline){
		// Pending QoS 0 deliveries are not stored for an offline client.
		QQueue<Data::Queued> stored;
		while(!m_dataPtr->queue.isEmpty()){
			auto queued = m_dataPtr->queue.dequeue();
			if(queued.message.GetQos() != 0){
				stored.enqueue(std::move(queued));
			}
		}
		m_dataPtr->queue.swap(stored);
	}
}

qint64 CMqttSession::GetOfflineSinceMs() const
{
	QMutexLocker locker(&m_mutex);
	return m_dataPtr->offlineSince;
}

void CMqttSession::SetSubscription(const QByteArray& topicFilter, int qos)
{
	QMutexLocker locker(&m_mutex);
	m_dataPtr->subscriptions.insert(topicFilter, qos);
}

bool CMqttSession::RemoveSubscription(const QByteArray& topicFilter)
{
	QMutexLocker locker(&m_mutex);
	return m_dataPtr->subscriptions.remove(topicFilter) != 0;
}

QHash<QByteArray, int> CMqttSession::GetSubscriptions() const
{
	QMutexLocker locker(&m_mutex);
	return m_dataPtr->subscriptions;
}

bool CMqttSession::HasWill() const
{
	QMutexLocker locker(&m_mutex);
	return m_dataPtr->hasWill;
}

CMqttMessage CMqttSession::GetWill() const
{
	QMutexLocker locker(&m_mutex);
	return m_dataPtr->will;
}

void CMqttSession::SetWill(const CMqttMessage& will)
{
	QMutexLocker locker(&m_mutex);
	m_dataPtr->will = will;
	m_dataPtr->hasWill = true;
}

void CMqttSession::ClearWill()
{
	QMutexLocker locker(&m_mutex);
	m_dataPtr->will = CMqttMessage();
	m_dataPtr->hasWill = false;
}

CMqttSession::EnqueueResult CMqttSession::EnqueueMessage(const CMqttMessage& message, quint64 commitTicket)
{
	QMutexLocker locker(&m_mutex);
	if(!m_dataPtr->online && message.GetQos() == 0){
		return ER_DROPPED_OFFLINE;
	}
	if(m_dataPtr->queue.size() >= m_dataPtr->maxQueued){
		return ER_DROPPED_QUEUE_FULL;
	}
	m_dataPtr->queue.enqueue(Data::Queued{message, commitTicket});
	return ER_QUEUED;
}

QList<CMqttSession::OutgoingMessage> CMqttSession::TakeMessagesToSend(quint64 committedTicket)
{
	QMutexLocker locker(&m_mutex);
	QList<OutgoingMessage> result;
	if(!m_dataPtr->online){
		return result;
	}
	while(!m_dataPtr->queue.isEmpty()){
		const Data::Queued& queued = m_dataPtr->queue.head();
		if(queued.ticket > committedTicket){
			// Not durable yet; the broker wakes the connection after the commit.
			break;
		}
		const CMqttMessage& message = queued.message;
		OutgoingMessage outgoing;
		if(message.GetQos() != 0){
			if(m_dataPtr->inflight.size() >= m_dataPtr->maxInflight){
				break;
			}
			outgoing.packetId = m_dataPtr->AllocateId();
			if(!outgoing.packetId){
				break;
			}
		}
		outgoing.message = m_dataPtr->queue.dequeue().message;
		if(outgoing.packetId){
			m_dataPtr->sendingOrder.push_back(outgoing.packetId);
			auto pos = m_dataPtr->sendingOrder.end();
			--pos;
			m_dataPtr->inflight.insert(outgoing.packetId, Data::Inflight{outgoing, false, pos});
		}
		result.append(outgoing);
	}
	return result;
}

bool CMqttSession::AcknowledgePuback(quint16 packetId)
{
	QMutexLocker locker(&m_mutex);
	auto it = m_dataPtr->inflight.find(packetId);
	if(it == m_dataPtr->inflight.end() || it.value().outgoing.message.GetQos() != 1){
		return false;
	}
	m_dataPtr->sendingOrder.erase(it.value().order);
	m_dataPtr->inflight.erase(it);
	return true;
}

bool CMqttSession::AcknowledgePubrec(quint16 packetId)
{
	QMutexLocker locker(&m_mutex);
	auto it = m_dataPtr->inflight.find(packetId);
	if(it == m_dataPtr->inflight.end() || it.value().outgoing.message.GetQos() != 2){
		return false;
	}
	if(!it.value().released){
		m_dataPtr->sendingOrder.erase(it.value().order);
		m_dataPtr->releaseOrder.push_back(packetId);
		auto pos = m_dataPtr->releaseOrder.end();
		--pos;
		it.value().order = pos;
		it.value().released = true;
	}
	return true;
}

bool CMqttSession::AcknowledgePubcomp(quint16 packetId)
{
	QMutexLocker locker(&m_mutex);
	auto it = m_dataPtr->inflight.find(packetId);
	if(it == m_dataPtr->inflight.end() || !it.value().released){
		return false;
	}
	m_dataPtr->releaseOrder.erase(it.value().order);
	m_dataPtr->inflight.erase(it);
	return true;
}

QList<CMqttSession::OutgoingMessage> CMqttSession::GetMessagesToResend() const
{
	QMutexLocker locker(&m_mutex);
	QList<OutgoingMessage> result;
	for(quint16 id : m_dataPtr->sendingOrder){
		auto outgoing = m_dataPtr->inflight.constFind(id).value().outgoing;
		outgoing.isDuplicate = true;
		result.append(outgoing);
	}
	return result;
}

QList<quint16> CMqttSession::GetPacketIdsToRelease() const
{
	QMutexLocker locker(&m_mutex);
	QList<quint16> result;
	for(quint16 id : m_dataPtr->releaseOrder){
		result.append(id);
	}
	return result;
}

int CMqttSession::GetInflightMessageCount() const
{
	QMutexLocker locker(&m_mutex);
	return static_cast<int>(m_dataPtr->inflight.size());
}

int CMqttSession::GetQueuedMessageCount() const
{
	QMutexLocker locker(&m_mutex);
	return static_cast<int>(m_dataPtr->queue.size());
}

bool CMqttSession::RegisterIncomingQos2(quint16 packetId)
{
	QMutexLocker locker(&m_mutex);
	if(packetId == 0 || m_dataPtr->incoming.contains(packetId)){
		return false;
	}
	m_dataPtr->incoming.insert(packetId);
	return true;
}

bool CMqttSession::ReleaseIncomingQos2(quint16 packetId)
{
	QMutexLocker locker(&m_mutex);
	return m_dataPtr->incoming.remove(packetId);
}

void CMqttSession::ClearMessages()
{
	QMutexLocker locker(&m_mutex);
	m_dataPtr->queue.clear();
	m_dataPtr->inflight.clear();
	m_dataPtr->sendingOrder.clear();
	m_dataPtr->releaseOrder.clear();
	m_dataPtr->incoming.clear();
	m_dataPtr->nextId = 1;
}


// The snapshot is a versioned encoding of durable MQTT session state only.
// A restored session is always offline; wills belong to a live connection.
QByteArray CMqttSession::SaveSnapshot() const
{
	QMutexLocker lock(&m_mutex);
	QByteArray snapshot;
	QDataStream out(&snapshot, QIODevice::WriteOnly);
	out.setVersion(QDataStream::Qt_6_0);
	out << quint32(0x4d515453) << quint16(2) << m_clientId << m_dataPtr->offlineSince << m_dataPtr->nextId << QDateTime::currentMSecsSinceEpoch();
	auto writeMessage = [&out](const CMqttMessage& message){
		out << message.GetTopic() << message.GetPayload() << qint32(message.GetQos()) << message.IsRetain();
	};
	out << quint32(m_dataPtr->subscriptions.size());
	for(auto it = m_dataPtr->subscriptions.cbegin(); it != m_dataPtr->subscriptions.cend(); ++it){
		out << it.key() << qint32(it.value());
	}
	quint32 queued = 0;
	for(const auto& item : m_dataPtr->queue) if(item.message.GetQos() != 0) ++queued;
	out << queued;
	for(const auto& item : m_dataPtr->queue) if(item.message.GetQos() != 0) writeMessage(item.message);
	auto writeInflight = [&](const std::list<quint16>& order){
		out << quint32(order.size());
		for(auto id : order){
			out << id;
			writeMessage(m_dataPtr->inflight.constFind(id).value().outgoing.message);
		}
	};
	writeInflight(m_dataPtr->sendingOrder);
	writeInflight(m_dataPtr->releaseOrder);
	out << quint32(m_dataPtr->incoming.size());
	for(auto id : m_dataPtr->incoming) out << id;
	return out.status() == QDataStream::Ok ? snapshot : QByteArray();
}

bool CMqttSession::RestoreSnapshot(const QByteArray& snapshot, qint64 interruptedAtMs)
{
	QMutexLocker lock(&m_mutex);
	if(m_isCleanSession || m_dataPtr->online || snapshot.isEmpty()) return false;
	QDataStream in(snapshot);
	in.setVersion(QDataStream::Qt_6_0);
	auto data = std::make_unique<Data>();
	data->maxInflight = m_dataPtr->maxInflight;
	data->maxQueued = m_dataPtr->maxQueued;
	quint32 magic = 0;
	quint16 version = 0;
	QByteArray clientId;
	in >> magic >> version >> clientId >> data->offlineSince >> data->nextId;
	if(magic != 0x4d515453 || (version != 1 && version != 2) || clientId != m_clientId || data->nextId == 0 || data->offlineSince < 0) return false;
	qint64 checkpointTime = 0;
	if(version == 2) in >> checkpointTime;
	if(in.status() != QDataStream::Ok || checkpointTime < 0) return false;
	if(data->offlineSince == 0){
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		const qint64 lastAlive = qMax(interruptedAtMs, checkpointTime);
		data->offlineSince = lastAlive > 0 ? qMin(lastAlive, now) : now;
	}
	auto readMessage = [&in](CMqttMessage& message){
		QByteArray topic, payload;
		qint32 qos = 0;
		bool retain = false;
		in >> topic >> payload >> qos >> retain;
		if(in.status() != QDataStream::Ok || qos < 1 || qos > 2 || !CMqttTopicFilter::IsValidTopicName(topic) || !CMqttWireTools::IsValidUtf8String(topic)) return false;
		message = CMqttMessage(topic, payload, qos, retain);
		return true;
	};
	auto readCount = [&in](quint32& count, quint32 limit){
		in >> count;
		return in.status() == QDataStream::Ok && count <= limit;
	};
	quint32 count = 0;
	if(!readCount(count, quint32(snapshot.size()))) return false;
	for(quint32 i = 0; i < count; ++i){
		QByteArray filter;
		qint32 qos = -1;
		in >> filter >> qos;
		if(in.status() != QDataStream::Ok || qos < 0 || qos > 2 || data->subscriptions.contains(filter) || !CMqttTopicFilter::IsValidTopicFilter(filter) || !CMqttWireTools::IsValidUtf8String(filter)) return false;
		data->subscriptions.insert(filter, qos);
	}
	if(!readCount(count, quint32(snapshot.size()))) return false;
	for(quint32 i = 0; i < count; ++i){
		CMqttMessage message;
		if(!readMessage(message)) return false;
		// A stored message is durable already.
		data->queue.enqueue(Data::Queued{message, 0});
	}
	auto readInflight = [&](std::list<quint16>& order, bool released){
		quint32 size = 0;
		if(!readCount(size, 65535)) return false;
		for(quint32 i = 0; i < size; ++i){
			OutgoingMessage outgoing;
			in >> outgoing.packetId;
			if(!outgoing.packetId || data->inflight.contains(outgoing.packetId) || !readMessage(outgoing.message) || (released && outgoing.message.GetQos() != 2)) return false;
			order.push_back(outgoing.packetId);
			auto pos = order.end();
			--pos;
			data->inflight.insert(outgoing.packetId, Data::Inflight{outgoing, released, pos});
		}
		return true;
	};
	if(!readInflight(data->sendingOrder, false) || !readInflight(data->releaseOrder, true) || !readCount(count, 65535)) return false;
	for(quint32 i = 0; i < count; ++i){
		quint16 id = 0;
		in >> id;
		if(!id || data->incoming.contains(id)) return false;
		data->incoming.insert(id);
	}
	if(in.status() != QDataStream::Ok || !in.atEnd()) return false;
	m_dataPtr.swap(data);
	return true;
}

bool CMqttSession::HasIncomingQos2(quint16 packetId) const
{
	QMutexLocker lock(&m_mutex);
	return m_dataPtr->incoming.contains(packetId);
}

} // namespace imtmqtt
