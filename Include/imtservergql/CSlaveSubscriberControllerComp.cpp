// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/CSlaveSubscriberControllerComp.h>


// Qt includes
#include <QtCore/QMutexLocker>

// ImtCore includes
#include <imthttp/CWebSocketRequest.h>


namespace imtservergql
{


// protected methods

bool CSlaveSubscriberControllerComp::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	for (int index = 0; index < m_subscriberControllerListCompPtr.GetCount(); index++){
		imtgql::IGqlSubscriberController* publisherPtr = m_subscriberControllerListCompPtr[index];
		if (publisherPtr != nullptr){
			if (publisherPtr->IsRequestSupported(gqlRequest)){
				return true;
			}
		}
	}

	return false;
}


bool CSlaveSubscriberControllerComp::IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const
{
	for (int index = 0; index < m_subscriberControllerListCompPtr.GetCount(); index++){
		imtgql::IGqlSubscriberController* publisherPtr = m_subscriberControllerListCompPtr[index];
		if (publisherPtr != nullptr && publisherPtr->IsRequestSupported(gqlRequest)){
			return publisherPtr->IsOpenFor(subscriberKind, gqlRequest);
		}
	}

	return false;
}


bool CSlaveSubscriberControllerComp::IsStartConfirmedLater(const imtgql::CGqlRequest& gqlRequest) const
{
	for (int index = 0; index < m_subscriberControllerListCompPtr.GetCount(); index++){
		const imtgql::IGqlSubscriberController* publisherPtr = m_subscriberControllerListCompPtr[index];
		if (publisherPtr != nullptr && publisherPtr->IsRequestSupported(gqlRequest)){
			return publisherPtr->IsStartConfirmedLater(gqlRequest);
		}
	}

	return false;
}


bool CSlaveSubscriberControllerComp::RegisterSubscription(
			const QByteArray& subscriptionId,
			const imtgql::CGqlRequest& gqlRequest,
			const imthttp::IRequest& networkRequest,
			QString& errorMessage)
{
	// Re-registering an id (the client resubscribes after refreshing its access token) has to
	// rebind the publisher: reporting success while leaving the previous binding in place kept
	// the subscription attached to a request that can no longer deliver anything.
	imtgql::IGqlSubscriberController* stalePublisherPtr = nullptr;
	const imthttp::CWebSocketRequest* webSocketRequestPtr = dynamic_cast<const imthttp::CWebSocketRequest*>(&networkRequest);
	const QByteArray connectionId = webSocketRequestPtr != nullptr ? webSocketRequestPtr->GetConnectionId() : QByteArray();
	Q_ASSERT(!connectionId.isEmpty());
	const PublisherKey key(connectionId, subscriptionId);
	{
		QMutexLocker lock(&m_publisherMapMutex);
		auto iter = m_publisherMap.find(key);
		if (iter != m_publisherMap.end()){
			stalePublisherPtr = iter.value();
			m_publisherMap.erase(iter);
		}
	}

	// Outside the lock — publishers may block or re-enter Unregister.
	if (stalePublisherPtr != nullptr){
		stalePublisherPtr->UnregisterSubscription(key.first, subscriptionId);
	}

	for (int index = 0; index < m_subscriberControllerListCompPtr.GetCount(); index++){
		imtgql::IGqlSubscriberController* publisherPtr = m_subscriberControllerListCompPtr[index];
		if (publisherPtr == nullptr){
			continue;
		}
		if (!publisherPtr->IsRequestSupported(gqlRequest)){
			continue;
		}

		// Nested register without the map lock — publishers may block or re-enter
		// Unregister; holding the mutex across that call risks deadlock.
		// The refusal of the first controller of the command is final, as its answer in IsOpenFor is: a later one may not know
		// the permission the first one asks for, e.g. that of a remote repository, and would send the subscriber everything.
		if (!publisherPtr->RegisterSubscription(subscriptionId, gqlRequest, networkRequest, errorMessage)){
			return false;
		}

		{
			QMutexLocker lock(&m_publisherMapMutex);
			// Another connection may have raced the same id (unlikely UUID) — keep first.
			if (!m_publisherMap.contains(key)){
				m_publisherMap.insert(key, publisherPtr);
			}
		}
		return true;
	}

	return false;
}


bool CSlaveSubscriberControllerComp::UnregisterSubscription(const QByteArray& connectionId, const QByteArray& subscriptionId)
{
	const PublisherKey key(connectionId, subscriptionId);
	imtgql::IGqlSubscriberController* publisherPtr = nullptr;
	{
		QMutexLocker lock(&m_publisherMapMutex);
		auto iter = m_publisherMap.find(key);
		if (iter == m_publisherMap.end()){
			return false;
		}
		publisherPtr = iter.value();
	}

	Q_ASSERT(publisherPtr != nullptr);
	if (publisherPtr == nullptr){
		return false;
	}

	const bool res = publisherPtr->UnregisterSubscription(connectionId, subscriptionId);
	if (res){
		QMutexLocker lock(&m_publisherMapMutex);
		m_publisherMap.remove(key);
	}
	return res;
}


} // namespace imtservergql
