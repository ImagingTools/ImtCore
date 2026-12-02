// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtnotifygql/CRelayedNotificationPublisherComp.h>


// Qt includes
#include <QtCore/QJsonDocument>

// ImtCore includes
#include <imtgql/imtgql.h>
#include <imtgql/IGqlContext.h>
#include <imtnotifygql/RelayedNotification.h>


namespace imtnotifygql
{


// public methods

// reimplemented (imtnotify::INotificationSender)

bool CRelayedNotificationPublisherComp::Send(const Audience& audience, const Message& message)
{
	if (audience.productId.isEmpty() || audience.userIds.isEmpty() || message.typeId.isEmpty()){
		return false;
	}

	RelayedNotification notification;
	notification.operation = RelayedNotification::O_SEND;
	notification.audience = audience;
	notification.message = message;

	return Publish(audience.productId, QJsonDocument(RelayedNotificationToJson(notification)).toJson(QJsonDocument::Compact));
}


bool CRelayedNotificationPublisherComp::Withdraw(const Audience& audience, const QByteArray& groupKey)
{
	if (audience.productId.isEmpty() || groupKey.isEmpty()){
		return false;
	}

	RelayedNotification notification;
	notification.operation = RelayedNotification::O_WITHDRAW;
	notification.audience = audience;
	notification.groupKey = groupKey;

	return Publish(audience.productId, QJsonDocument(RelayedNotificationToJson(notification)).toJson(QJsonDocument::Compact));
}


// protected methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CRelayedNotificationPublisherComp::IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const
{
	// Delivered to the server of a product by its identity only, whatever the permissions of its token
	if (subscriberKind == SK_RECIPIENT){
		return m_readPermissionsAttrPtr.GetCount() == 0 && IsRequestSupported(gqlRequest);
	}

	return BaseClass::IsOpenFor(subscriberKind, gqlRequest);
}


// private methods

bool CRelayedNotificationPublisherComp::Publish(const QByteArray& productId, const QByteArray& data) const
{
	if (!m_commandIdsAttrPtr.IsValid() || m_commandIdsAttrPtr.GetCount() == 0){
		return false;
	}

	return PublishDataFiltered(m_commandIdsAttrPtr[0], data, [productId](const imtgql::CGqlRequest& gqlRequest) -> bool {
		const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();

		// A user, even one signed in through that server, never gets the notifications of others
		return contextPtr != nullptr && imtgql::GetSenderServerProductId(*contextPtr) == productId;
	});
}


} // namespace imtnotifygql


