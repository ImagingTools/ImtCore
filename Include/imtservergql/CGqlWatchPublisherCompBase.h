// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMap>
#include <QtCore/QMutex>
#include <QtCore/QPair>

// ImtCore includes
#include <imtservergql/CGqlPublisherCompBase.h>


namespace imtservergql
{


/**
	Base of a publisher whose subscriptions each watch a source of events, e.g. a folder of a file system or an upload.
	A subscription starts its watch (AddWatch()) in the context of its request, after the checks of the subscriber; an event of the
	watch (PublishWatchEvent()) goes to that subscriber only. The watch ends (RemoveWatch()) when the subscriber unsubscribes, when
	its connection drops and when the publisher is destroyed. An event that the source reports while AddWatch() runs, before the
	watch is known, reaches the subscriber once AddWatch() returns, before the later events of the watch.
*/
class CGqlWatchPublisherCompBase: public CGqlPublisherCompBase
{
public:
	typedef CGqlPublisherCompBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CGqlWatchPublisherCompBase);
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool RegisterSubscription(
				const QByteArray& subscriptionId,
				const imtgql::CGqlRequest& gqlRequest,
				const imtrest::IRequest& networkRequest,
				QString& errorMessage) override;
	virtual bool UnregisterSubscription(const QByteArray& connectionId, const QByteArray& subscriptionId) override;

protected:
	/**
		Starts the watch of a subscription in the context of its request.
		\param gqlRequest [INPUT] - the request of the subscription
		\param watchId [OUTPUT] - the watch, as the events of PublishWatchEvent() name it
		\param errorMessage [OUTPUT] - why the subscription is refused
		\return \c true if the watch is started
	*/
	virtual bool AddWatch(const imtgql::CGqlRequest& gqlRequest, QByteArray& watchId, QString& errorMessage) = 0;

	/**
		Stops a watch. It is called without the locks of the publisher: the source may be calling PublishWatchEvent() meanwhile.
	*/
	virtual void RemoveWatch(const QByteArray& watchId) = 0;

	/**
		Sends an event of a watch to its subscriber. Of the events of a watch that is being added the last one is kept until the watch
		is known, the event of an ended watch is dropped. It may be called from any thread; the events of a watch reach the subscriber
		in the order of the calls when the source does not call it for one watch from several threads at once.
	*/
	void PublishWatchEvent(const QByteArray& watchId, const QByteArray& commandId, const QByteArray& data);

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentDestroyed() override;

private:
	// Connection ID and subscription ID
	using SubscriptionKey = QPair<QByteArray, QByteArray>;

	struct WatchEvent
	{
		QByteArray commandId;
		QByteArray data;
	};

	void PushWatchEvent(const SubscriptionKey& subscriptionKey, const WatchEvent& event);

	// Taken before m_mutex of the base class when both are held: the kept event is sent under it
	QMutex m_watchMutex;
	QMap<QByteArray, SubscriptionKey> m_subscriptionsOfWatches;
	QMap<SubscriptionKey, QByteArray> m_watchesOfSubscriptions;
	// The calls of AddWatch in progress, and the last event reported meanwhile of each watch not known yet
	int m_addingWatchCount = 0;
	QMap<QByteArray, WatchEvent> m_eventsOfAddedWatches;
};


} // namespace imtservergql
