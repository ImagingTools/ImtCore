// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtclientgql/CSubscriberCompBase.h>
#include <imtnotify/INotificationSender.h>


namespace imtnotifygql
{


/**
	Receives the notifications another server publishes for the users of this product (CRelayedNotificationPublisherComp)
	and sends them to the inboxes of this product. The subscription is made by this server with its own token.
*/
class CRelayedNotificationReceiverComp: public imtclientgql::CSubscriberCompBase
{
public:
	typedef imtclientgql::CSubscriberCompBase BaseClass;

	I_BEGIN_COMPONENT(CRelayedNotificationReceiverComp);
		I_ASSIGN(m_notificationSenderCompPtr, "NotificationSender", "Notification center of this product", true, "NotificationSender");
		I_ASSIGN(m_productIdAttrPtr, "ProductId", "Product whose inboxes get the notifications", true, "");
	I_END_COMPONENT;

protected:
	// reimplemented (imtclientgql::IGqlSubscriptionClient)
	virtual void OnResponseReceived(const QByteArray& subscriptionId, const QByteArray& subscriptionData) override;

private:
	I_REF(imtnotify::INotificationSender, m_notificationSenderCompPtr);
	I_ATTR(QByteArray, m_productIdAttrPtr);
};


} // namespace imtnotifygql


