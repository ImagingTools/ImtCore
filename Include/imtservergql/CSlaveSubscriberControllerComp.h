// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QMutex>

// ImtCore includes
#include <imtservergql/CGqlPublisherCompBase.h>


namespace imtservergql
{


class CSlaveSubscriberControllerComp:
			public ilog::CLoggerComponentBase,
			virtual public imtgql::IGqlSubscriberController
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CSlaveSubscriberControllerComp);
		I_REGISTER_INTERFACE(imtgql::IGqlSubscriberController)
		I_ASSIGN_MULTI_0(m_subscriberControllerListCompPtr, "SubscriberController", "Slave subscriber controller", false);
	I_END_COMPONENT;

	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool IsStartConfirmedLater(const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool RegisterSubscription(
		const QByteArray& subscriptionId,
		const imtgql::CGqlRequest& gqlRequest,
		const imthttp::IRequest& networkRequest,
		QString& errorMessage) override;
	virtual bool UnregisterSubscription(const QByteArray& connectionId, const QByteArray& subscriptionId) override;

protected:
	I_MULTIREF(imtgql::IGqlSubscriberController, m_subscriberControllerListCompPtr);

	// Key: connection-ID and subscription-ID
	typedef QPair<QByteArray, QByteArray> PublisherKey;
	typedef QMap<PublisherKey, imtgql::IGqlSubscriberController*> PublisherMap;
	// Shared across WebSocket threads (CWebSocketThread per connection) — must be locked.
	mutable QMutex m_publisherMapMutex;
	PublisherMap m_publisherMap;
};


} // namespace imtservergql


