// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtnotify/INotificationSender.h>
#include <imtservergql/CGqlPublisherCompBase.h>


namespace imtnotifygql
{


/**
	Sender of the notifications for the users of another product, whose server uses this one (e.g. the support server
	keeping the tickets of ProLife). The authorization server takes notifications only from the server of their product,
	so they are published here to that server, which sends them to its own inboxes (CRelayedNotificationReceiverComp).
	Only the server of the product of the audience receives them; a notification sent while it is disconnected is lost.
*/
class CRelayedNotificationPublisherComp:
			public imtservergql::CGqlPublisherCompBase,
			virtual public imtnotify::INotificationSender
{
public:
	typedef imtservergql::CGqlPublisherCompBase BaseClass;

	I_BEGIN_COMPONENT(CRelayedNotificationPublisherComp);
		I_REGISTER_INTERFACE(imtnotify::INotificationSender);
	I_END_COMPONENT;

	// reimplemented (imtnotify::INotificationSender)
	virtual bool Send(const Audience& audience, const Message& message) override;
	virtual bool Withdraw(const Audience& audience, const QByteArray& groupKey) override;

protected:
	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const override;

private:
	bool Publish(const QByteArray& productId, const QByteArray& data) const;
};


} // namespace imtnotifygql


