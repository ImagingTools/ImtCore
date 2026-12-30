// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <istd/IChangeable.h>

// ImtCore includes
#include <imtclientgql/IGqlSubscriptionClient.h>
#include <imtclientgql/IGqlSubscriptionManager.h>
#include <imthttp/IProtocolEngine.h>
#include <imtservergql/CGqlPublisherCompBase.h>


namespace imtservergql
{


/**
	A bridge component that combines CGqlPublisherCompBase (server-side publish)
	with IGqlSubscriptionClient (client-side subscribe) in a single component.

	Uses lazy registration: upstream subscriptions are created only when a real
	client subscribes, forwarding the client's GQL context (user/token) to the
	remote server. This ensures the remote server can identify the user.

	The start of a client is confirmed when the remote server has confirmed its subscription: until then an event there reaches
	nobody, and a client that takes itself for subscribed would never learn of it.

	A message of one of the \c AccessCommandIds tells that the access of the user of the subscription changed at the remote server.
	The bridge changes with it, before the message goes on: what this server keeps about the access of the user is not used any more
	when the client asks again. The change set names the user (imtbase::IObjectCollection::CN_OBJECT_DATA_CHANGED).
*/
class CPublisherSubscriberBridgeComp: public CGqlPublisherCompBase,
                                      virtual public imtclientgql::IGqlSubscriptionClient,
                                      virtual public istd::IChangeable
{
public:
	typedef CGqlPublisherCompBase BaseClass;

	I_BEGIN_COMPONENT(CPublisherSubscriberBridgeComp);
		I_ASSIGN(m_subscriptionManagerCompPtr, "SubscriptionManager", "Subscription manager for registering subscriptions", true, "SubscriptionManager");
		I_ASSIGN_MULTI_0(m_accessCommandIdsAttrPtr, "AccessCommandIds", "Commands whose messages tell a change of the access of the user of the subscription", false);
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlSubscriberController via CGqlPublisherCompBase)
	virtual bool IsStartConfirmedLater(const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool RegisterSubscription(
				const QByteArray& subscriptionId,
				const imtgql::CGqlRequest& gqlRequest,
				const imthttp::IRequest& networkRequest,
				QString& errorMessage) override;
	virtual bool UnregisterSubscription(const QByteArray& connectionId, const QByteArray& subscriptionId) override;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imtclientgql::IGqlSubscriptionClient)
	virtual void OnResponseReceived(
				const QByteArray& subscriptionId,
				const QByteArray& subscriptionData) override;
	virtual void OnSubscriptionStatusChanged(
				const QByteArray& subscriptionId,
				const SubscriptionStatus& status,
				const QString& message) override;

private:
	using ClientSubscription = QPair<QByteArray, QByteArray>; // Connection ID, subscription ID.
	struct ClientEntry
	{
		QByteArray upstreamSubscriptionId;
		QByteArray commandId;
		QByteArray userId;
		/// Alive while the entry is there: UnregisterSubscription removes it before the request is destroyed
		const imthttp::IRequest* requestPtr = nullptr;
		/// What the client was told last: SS_IN_REGISTRATION - nothing yet, SS_REGISTERED or SS_REFUSED
		SubscriptionStatus toldStatus = SS_IN_REGISTRATION;
	};

	void NotifyAccessChanged(const QByteArray& upstreamSubscriptionId, const QByteArray& commandId);
	/// Both are called under m_bridgeMutex
	void ConfirmStart(const QByteArray& subscriptionId, ClientEntry& clientEntry) const;
	void RefuseSubscription(const QByteArray& subscriptionId, ClientEntry& clientEntry, const QString& message) const;
	void SendToClient(const ClientEntry& clientEntry, imthttp::IProtocolEngine::StatusCode statusCode, const QByteArray& body) const;

private:
	I_REF(imtclientgql::IGqlSubscriptionManager, m_subscriptionManagerCompPtr);
	I_MULTIATTR(QByteArray, m_accessCommandIdsAttrPtr);

	// An event finds its clients by these, whatever the number of the other subscribers. Both under m_bridgeMutex, which
	// is locked before m_mutex and kept while the clients are told
	QHash<ClientSubscription, ClientEntry> m_clientEntries;
	QHash<QByteArray, QList<ClientSubscription>> m_upstreamToClientsMap;

	mutable QMutex m_bridgeMutex;
};


} // namespace imtservergql


