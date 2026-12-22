// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtnotifygql/CRelayedNotificationReceiverComp.h>


// Qt includes
#include <QtCore/QJsonDocument>

// ImtCore includes
#include <imtnotifygql/RelayedNotification.h>


namespace imtnotifygql
{


namespace
{


// The event may come wrapped ({"data": {"<command>": {...}}}) or as the bare object
QJsonObject FindNotificationObject(const QJsonObject& object)
{
	if (object.contains(QStringLiteral("operation"))){
		return object;
	}

	for (auto it = object.constBegin(); it != object.constEnd(); ++it){
		QJsonObject nested;
		if (it.value().isObject()){
			nested = FindNotificationObject(it.value().toObject());
		}
		else if (it.value().isString()){
			const QJsonDocument nestedDocument = QJsonDocument::fromJson(it.value().toString().toUtf8());
			if (nestedDocument.isObject()){
				nested = FindNotificationObject(nestedDocument.object());
			}
		}

		if (!nested.isEmpty()){
			return nested;
		}
	}

	return QJsonObject();
}


} // namespace


// protected methods

// reimplemented (imtclientgql::IGqlSubscriptionClient)

void CRelayedNotificationReceiverComp::OnResponseReceived(const QByteArray& /*subscriptionId*/, const QByteArray& subscriptionData)
{
	const QJsonDocument document = QJsonDocument::fromJson(subscriptionData);
	if (!document.isObject()){
		return;
	}

	RelayedNotification notification;
	if (!RelayedNotificationFromJson(FindNotificationObject(document.object()), notification)){
		SendWarningMessage(0, QStringLiteral("A relayed notification could not be read"), "CRelayedNotificationReceiverComp");

		return;
	}

	notification.audience.productId = *m_productIdAttrPtr;

	const bool isDone = (notification.operation == RelayedNotification::O_WITHDRAW)
				? m_notificationSenderCompPtr->Withdraw(notification.audience, notification.groupKey)
				: m_notificationSenderCompPtr->Send(notification.audience, notification.message);
	if (!isDone){
		SendWarningMessage(0, QStringLiteral("A relayed notification '%1' could not be passed to the notification center")
					.arg(QString::fromUtf8(notification.message.typeId)), "CRelayedNotificationReceiverComp");
	}
}


} // namespace imtnotifygql


