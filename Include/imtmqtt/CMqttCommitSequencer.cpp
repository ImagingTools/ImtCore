// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttCommitSequencer.h>


// STL includes
#include <atomic>

// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QWaitCondition>


namespace imtmqtt
{


struct CMqttCommitSequencer::Data
{
	struct Pending
	{
		quint64 ticket = 0;
		bool isEmpty = false;
		IMqttSessionStore::Change change;
	};

	// Bounds the size of one transaction; the next leader takes the rest.
	static constexpr int MaxBatchSize = 256;

	mutable QMutex mutex;
	QWaitCondition changed;
	IMqttSessionStore* store = nullptr;
	QList<Pending> pending;
	quint64 lastSubmitted = 0;
	std::atomic<quint64> committed{0};
	// First ticket of the failed batch; 0 without a failure.
	quint64 failedFrom = 0;
	bool isLeaderActive = false;
	QHash<quint64, QByteArray> eventIds;

	bool IsFailedTicket(quint64 ticket) const
	{
		return failedFrom != 0 && ticket >= failedFrom;
	}

	// Called with the mutex locked; unlocks it during the store call.
	void CommitBatch(QMutexLocker<QMutex>& lock)
	{
		QList<Pending> batch;
		const int count = qMin(int(pending.size()), MaxBatchSize);
		batch.reserve(count);
		for(int i = 0; i < count; ++i){
			batch.append(pending.takeFirst());
		}
		QList<IMqttSessionStore::Change> changes;
		QList<quint64> tickets;
		for(auto& item : batch){
			if(!item.isEmpty){
				changes.append(std::move(item.change));
				tickets.append(item.ticket);
			}
		}
		IMqttSessionStore* const storePtr = store;
		lock.unlock();
		const bool ok = changes.isEmpty() || (storePtr != nullptr && storePtr->CommitChanges(changes));
		lock.relock();
		if(ok){
			for(int i = 0; i < changes.size(); ++i){
				if(changes[i].kind == IMqttSessionStore::Change::CK_INCOMING_EVENT){
					eventIds.insert(tickets[i], changes[i].eventId);
				}
			}
			committed.store(batch.last().ticket, std::memory_order_release);
		}
		else{
			// An ambiguous commit is never retried: everything from this batch on fails.
			failedFrom = batch.first().ticket;
			pending.clear();
		}
		changed.wakeAll();
	}
};


CMqttCommitSequencer::CMqttCommitSequencer()
	:m_dataPtr(std::make_unique<Data>())
{
}


CMqttCommitSequencer::~CMqttCommitSequencer() = default;


void CMqttCommitSequencer::Reset(IMqttSessionStore* storePtr)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	Q_ASSERT(!m_dataPtr->isLeaderActive);
	m_dataPtr->store = storePtr;
	m_dataPtr->pending.clear();
	m_dataPtr->eventIds.clear();
	m_dataPtr->failedFrom = 0;
	m_dataPtr->committed.store(m_dataPtr->lastSubmitted, std::memory_order_release);
}


quint64 CMqttCommitSequencer::GetNextTicket() const
{
	QMutexLocker lock(&m_dataPtr->mutex);
	return m_dataPtr->lastSubmitted + 1;
}


quint64 CMqttCommitSequencer::Submit(const IMqttSessionStore::Change& change)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	const quint64 ticket = ++m_dataPtr->lastSubmitted;
	if(m_dataPtr->failedFrom == 0){
		m_dataPtr->pending.append(Data::Pending{ticket, false, change});
	}
	return ticket;
}


quint64 CMqttCommitSequencer::SubmitEmpty()
{
	QMutexLocker lock(&m_dataPtr->mutex);
	const quint64 ticket = ++m_dataPtr->lastSubmitted;
	if(m_dataPtr->failedFrom != 0){
		return ticket;
	}
	if(m_dataPtr->pending.isEmpty() && !m_dataPtr->isLeaderActive){
		// All smaller tickets are committed: nothing to wait for.
		m_dataPtr->committed.store(ticket, std::memory_order_release);
	}
	else{
		m_dataPtr->pending.append(Data::Pending{ticket, true, {}});
	}
	return ticket;
}


bool CMqttCommitSequencer::Wait(quint64 ticket, QByteArray* eventIdPtr)
{
	QMutexLocker lock(&m_dataPtr->mutex);
	for(;;){
		if(m_dataPtr->IsFailedTicket(ticket)){
			return false;
		}
		if(m_dataPtr->committed.load(std::memory_order_acquire) >= ticket){
			if(eventIdPtr != nullptr){
				*eventIdPtr = m_dataPtr->eventIds.take(ticket);
			}
			return true;
		}
		if(!m_dataPtr->isLeaderActive && !m_dataPtr->pending.isEmpty()){
			// Lead until the own ticket is done; a waiting thread takes over the rest.
			m_dataPtr->isLeaderActive = true;
			while(!m_dataPtr->pending.isEmpty() && m_dataPtr->failedFrom == 0 &&
						m_dataPtr->committed.load(std::memory_order_acquire) < ticket){
				m_dataPtr->CommitBatch(lock);
			}
			m_dataPtr->isLeaderActive = false;
			m_dataPtr->changed.wakeAll();
			continue;
		}
		if(!m_dataPtr->isLeaderActive){
			// A ticket that was never submitted can never be committed.
			Q_ASSERT(false);
			return false;
		}
		m_dataPtr->changed.wait(&m_dataPtr->mutex);
	}
}


quint64 CMqttCommitSequencer::GetCommittedTicket() const
{
	return m_dataPtr->committed.load(std::memory_order_acquire);
}


bool CMqttCommitSequencer::IsFailed() const
{
	QMutexLocker lock(&m_dataPtr->mutex);
	return m_dataPtr->failedFrom != 0;
}


} // namespace imtmqtt


