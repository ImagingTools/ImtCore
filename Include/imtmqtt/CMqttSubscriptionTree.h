// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QReadWriteLock>


namespace imtmqtt
{


/**
	Index of the subscriptions of all clients by the levels of the topic filters: finds the subscribers of a topic name
	without going through all subscriptions.
	All methods are thread-safe: Match() is called by many threads at once, the changes are rare; a read-write lock guards the tree.
	The filters are valid (CMqttTopicFilter::IsValidTopicFilter); the tree does not check them again.
*/
class CMqttSubscriptionTree
{
public:
	/**
		Subscribers of a topic name: the client id and the largest QoS of its matching subscriptions.
	*/
	using SubscriberMap = QHash<QByteArray, int>;

	CMqttSubscriptionTree();
	~CMqttSubscriptionTree();

	/**
		Add the subscription of a client, or change the QoS of its subscription with the same filter.
		\return True if the subscription is new, false if it replaced one.
	*/
	bool Subscribe(
				const QByteArray& clientId,
				const QByteArray& topicFilter,
				int qos);

	/**
		Remove the subscription of a client with exactly this filter.
		\return False if the client had no such subscription.
	*/
	bool Unsubscribe(const QByteArray& clientId, const QByteArray& topicFilter);

	/**
		Remove all subscriptions of a client.
	*/
	void RemoveClient(const QByteArray& clientId);

	/**
		Find the subscribers of a topic name by the rules of CMqttTopicFilter::IsMatch.
		A client with several matching subscriptions is returned once, with the largest QoS of them.
	*/
	SubscriberMap Match(const QByteArray& topicName) const;

	/**
		Get the number of all subscriptions of all clients.
	*/
	int GetSubscriptionCount() const;

private:
	/**
		Node of a level of the filters. The implementation may change the private part freely.
	*/
	struct Node;

	std::unique_ptr<Node> m_rootPtr;
	mutable QReadWriteLock m_lock;
};


} // namespace imtmqtt

