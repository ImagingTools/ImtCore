// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <list>

// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QPair>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <iqt/ITranslationManager.h>

// ImtCore includes
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/IResponseDispatcher.h>
#include <imtgql/IGqlRequestHandler.h>
#include <imtgql/IGqlSubscriberController.h>
#include <imtservergql/IServerTokenReceiver.h>


namespace imtservergql
{


class CGqlPublisherCompBase:
			public ilog::CLoggerComponentBase,
			virtual public imtgql::IGqlSubscriberController,
			virtual public imthttp::IRequestEventHandler
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_BASE_COMPONENT(CGqlPublisherCompBase);
		I_REGISTER_INTERFACE(imtgql::IGqlSubscriberController);
		I_ASSIGN_MULTI_0(m_commandIdsAttrPtr, "CommandIds", "List of model-IDs for GraphQL-response", true);
		I_ASSIGN_MULTI_0(m_readPermissionsAttrPtr, "ReadPermissions", "Permissions reading this channel: a user needs one of them", false);
		I_ASSIGN(m_requestManagerCompPtr, "RequestManager", "Response dispatcher registered for the server", true, "RequestManager");
		I_ASSIGN(m_serverTokenReceiverCompPtr, "ServerTokenReceiver", "While it takes the servers of products without tokens, a subscriber who has not signed in reads this channel too, as before server tokens", false, "ServerTokenReceiver");
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool RegisterSubscription(
				const QByteArray& subscriptionId,
				const imtgql::CGqlRequest& gqlRequest,
				const imthttp::IRequest& networkRequest,
				QString& errorMessage) override;
	virtual bool UnregisterSubscription(const QByteArray& connectionId, const QByteArray& subscriptionId) override;

	// reimplemented (imthttp::IRequestEventHandler)
	virtual void OnRequestDestroyed(imthttp::IRequest* request) override;

protected:
	static QByteArray GetConnectionId(const imthttp::IRequest& networkRequest);

	virtual bool PushDataToSubscriber(const QByteArray& subscriptionId, const QByteArray& commandId, const QByteArray& data, const imthttp::IRequest& networkRequest, const bool useAwsStyle = true) const;
	virtual bool PublishData(const QByteArray& commandId, const QByteArray& data) const;
	virtual bool PublishDataFiltered(
		const QByteArray& commandId,
		const QByteArray& data,
		std::function<bool(const imtgql::CGqlRequest&)> predicate) const;

	/**
		The users of the subscriptions of the command the predicate accepts, each once. They are read under the lock of the
		subscriptions and given after it: a check that reads the database is made on them without holding it, then the
		data is published to the ones it leaves. The predicate must not read the database.
	*/
	QByteArrayList GetSubscriberUserIds(const QByteArray& commandId, std::function<bool(const imtgql::CGqlRequest&)> predicate) const;

protected:
	I_MULTIATTR(QByteArray, m_commandIdsAttrPtr);
	I_MULTIATTR(QByteArray, m_readPermissionsAttrPtr);
	I_REF(imthttp::IResponseDispatcher, m_requestManagerCompPtr);
	I_REF(IServerTokenReceiver, m_serverTokenReceiverCompPtr);

	struct RequestNetworks
	{
		imtgql::CGqlRequest gqlRequest;
		QMap<QByteArray, QList<const imthttp::IRequest*>> networkRequests; // Subscription-ID -> NetworkRequests (one per connection)

		RequestNetworks()
			:gqlRequest(imtgql::IGqlRequest::RT_SUBSCRIPTION)
		{
		}
	};

	/**
		The subscribers in the order of their registration. They are found by their subscription and by their request without a search
		through all of them: thousands of users register at the same time, each with a request of its own.
		The network requests of an element are changed only by the methods, not through the iterators.
	*/
	class SubscriberList
	{
	public:
		typedef std::list<RequestNetworks>::iterator iterator;
		typedef std::list<RequestNetworks>::const_iterator const_iterator;

		iterator begin() { return m_entries.begin(); }
		iterator end() { return m_entries.end(); }
		const_iterator begin() const { return m_entries.cbegin(); }
		const_iterator end() const { return m_entries.cend(); }
		bool isEmpty() const { return m_entries.empty(); }
		qsizetype size() const { return qsizetype(m_entries.size()); }
		const RequestNetworks& first() const { return m_entries.front(); }

		/**
			Add an element as it is, with all its network requests.
		*/
		void append(const RequestNetworks& entry);

		bool Contains(const QByteArray& connectionId, const QByteArray& subscriptionId) const;

		/**
			Add a subscription. The subscriptions with equal requests share one element.
		*/
		void Add(const QByteArray& subscriptionId, const imtgql::CGqlRequest& gqlRequest, const imthttp::IRequest& networkRequest);
		bool Remove(const QByteArray& connectionId, const QByteArray& subscriptionId);

	private:
		typedef QPair<QByteArray, QByteArray> SubscriptionKey;

		/// Equal requests have equal keys, different ones can have equal keys as well.
		static size_t GetRequestKey(const imtgql::CGqlRequest& gqlRequest);

		std::list<RequestNetworks> m_entries;
		QMultiHash<size_t, iterator> m_requestIndex;
		QHash<SubscriptionKey, iterator> m_subscriptionIndex; // Connection-ID and subscription-ID
	};

	mutable SubscriberList m_registeredSubscribers;
	mutable QMutex m_mutex;
};


} // namespace imtservergql

