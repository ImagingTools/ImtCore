// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CGqlWatchPublisherCompBase.h>


// std includes
#include <utility>


namespace imtservergql
{


// public methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CGqlWatchPublisherCompBase::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imtrest::IRequest& networkRequest,
			QString& errorMessage)
{
	// The checks of the subscriber go first: a source is watched for an accepted subscription only
	if (!BaseClass::RegisterSubscription(subscriptionId, gqlRequest, networkRequest, errorMessage)){
		return false;
	}

	const QByteArray connectionId = GetConnectionId(networkRequest);
	{
		// The source may report an event before AddWatch returns: it is kept until the watch is known
		QMutexLocker watchLocker(&m_watchMutex);
		++m_addingWatchCount;
	}

	QByteArray watchId;
	const bool isWatchAdded = AddWatch(gqlRequest, watchId, errorMessage);

	const SubscriptionKey subscriptionKey(connectionId, subscriptionId);
	{
		QMutexLocker watchLocker(&m_watchMutex);
		// The subscription cannot have ended meanwhile: it is unregistered only after this call (see the class description)
		if (isWatchAdded){
			m_subscriptionsOfWatches.insert(watchId, subscriptionKey);
			m_watchesOfSubscriptions.insert(subscriptionKey, watchId);

			// Sent under the lock: a later event of the watch waits for it in PublishWatchEvent and cannot pass it
			const auto keptIter = m_eventsOfAddedWatches.find(watchId);
			if (keptIter != m_eventsOfAddedWatches.end()){
				PushWatchEvent(subscriptionKey, keptIter.value());
				m_eventsOfAddedWatches.erase(keptIter);
			}
		}

		// The events still kept belong to no added watch
		if (--m_addingWatchCount == 0){
			m_eventsOfAddedWatches.clear();
		}
	}

	if (!isWatchAdded){
		BaseClass::UnregisterSubscription(connectionId, subscriptionId);

		return false;
	}

	return true;
}


bool CGqlWatchPublisherCompBase::UnregisterSubscription(const QByteArray& connectionId, const QByteArray& subscriptionId)
{
	QByteArray watchId;
	{
		QMutexLocker watchLocker(&m_watchMutex);
		watchId = m_watchesOfSubscriptions.take(SubscriptionKey(connectionId, subscriptionId));
		m_subscriptionsOfWatches.remove(watchId);
	}

	// Outside of the locks: the source may be calling PublishWatchEvent, which takes them
	if (!watchId.isEmpty()){
		RemoveWatch(watchId);
	}

	return BaseClass::UnregisterSubscription(connectionId, subscriptionId);
}


// protected methods

void CGqlWatchPublisherCompBase::PublishWatchEvent(const QByteArray& watchId, const QByteArray& commandId, const QByteArray& data)
{
	SubscriptionKey subscriptionKey;
	{
		QMutexLocker watchLocker(&m_watchMutex);
		const auto found = m_subscriptionsOfWatches.constFind(watchId);
		if (found == m_subscriptionsOfWatches.constEnd()){
			// The watch may be in AddWatch yet, otherwise the subscription has ended meanwhile
			if (m_addingWatchCount > 0){
				m_eventsOfAddedWatches.insert(watchId, WatchEvent{commandId, data});
			}

			return;
		}

		subscriptionKey = found.value();
	}

	PushWatchEvent(subscriptionKey, WatchEvent{commandId, data});
}


// reimplemented (icomp::CComponentBase)

void CGqlWatchPublisherCompBase::OnComponentDestroyed()
{
	QByteArrayList watchIds;
	{
		QMutexLocker watchLocker(&m_watchMutex);
		watchIds = m_subscriptionsOfWatches.keys();
		m_subscriptionsOfWatches.clear();
		m_watchesOfSubscriptions.clear();
	}

	for (const QByteArray& watchId : std::as_const(watchIds)){
		RemoveWatch(watchId);
	}

	BaseClass::OnComponentDestroyed();
}


// private methods

void CGqlWatchPublisherCompBase::PushWatchEvent(const SubscriptionKey& subscriptionKey, const WatchEvent& event)
{
	// The requests of the subscribers stay alive while m_mutex is held (see CGqlPublisherCompBase::PublishDataFiltered)
	QMutexLocker locker(&m_mutex);
	for (const RequestNetworks& entry : std::as_const(m_registeredSubscribers)){
		const auto found = entry.networkRequests.constFind(subscriptionKey.second);
		if (found == entry.networkRequests.constEnd()){
			continue;
		}

		for (const imtrest::IRequest* requestPtr : found.value()){
			if (requestPtr != nullptr && GetConnectionId(*requestPtr) == subscriptionKey.first){
				PushDataToSubscriber(subscriptionKey.second, event.commandId, event.data, *requestPtr);

				return;
			}
		}
	}
}


} // namespace imtservergql
