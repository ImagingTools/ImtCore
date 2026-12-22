// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtnotify/INotificationSender.h>


namespace imtnotifygql
{


/**
	A notification a server passes to the server of another product, which sends it to the inboxes of its own product.
*/
struct RelayedNotification
{
	enum Operation
	{
		O_SEND,
		O_WITHDRAW
	};

	Operation operation = O_SEND;
	imtnotify::INotificationSender::Audience audience;
	imtnotify::INotificationSender::Message message;
	QByteArray groupKey;
};


inline QJsonObject ObjectLinkToJson(const imtnotify::ObjectLinkInfo& link)
{
	QJsonObject retVal;
	retVal.insert(QStringLiteral("id"), QString::fromUtf8(link.id));
	retVal.insert(QStringLiteral("typeId"), QString::fromUtf8(link.typeId));
	retVal.insert(QStringLiteral("name"), link.name);

	return retVal;
}


inline imtnotify::ObjectLinkInfo ObjectLinkFromJson(const QJsonObject& object)
{
	imtnotify::ObjectLinkInfo retVal;
	retVal.id = object.value(QStringLiteral("id")).toString().toUtf8();
	retVal.typeId = object.value(QStringLiteral("typeId")).toString().toUtf8();
	retVal.name = object.value(QStringLiteral("name")).toString();

	return retVal;
}


inline QJsonObject RelayedNotificationToJson(const RelayedNotification& notification)
{
	QJsonArray userIds;
	for (const QByteArray& userId : notification.audience.userIds){
		userIds.append(QString::fromUtf8(userId));
	}

	QJsonObject retVal;
	retVal.insert(QStringLiteral("operation"), notification.operation == RelayedNotification::O_WITHDRAW ? QStringLiteral("withdraw") : QStringLiteral("send"));
	retVal.insert(QStringLiteral("tenantId"), QString::fromUtf8(notification.audience.tenantId));
	retVal.insert(QStringLiteral("userIds"), userIds);

	if (notification.operation == RelayedNotification::O_WITHDRAW){
		retVal.insert(QStringLiteral("groupKey"), QString::fromUtf8(notification.groupKey));

		return retVal;
	}

	const imtnotify::INotificationSender::Message& message = notification.message;

	QJsonArray arguments;
	for (const imtnotify::NotificationArgument& argument : message.arguments){
		QJsonObject argumentObject;
		argumentObject.insert(QStringLiteral("id"), QString::fromUtf8(argument.id));
		argumentObject.insert(QStringLiteral("kind"), int(argument.kind));
		argumentObject.insert(QStringLiteral("value"), argument.value);
		argumentObject.insert(QStringLiteral("objectId"), QString::fromUtf8(argument.objectId));
		argumentObject.insert(QStringLiteral("objectTypeId"), QString::fromUtf8(argument.objectTypeId));
		arguments.append(argumentObject);
	}

	retVal.insert(QStringLiteral("typeId"), QString::fromUtf8(message.typeId));
	retVal.insert(QStringLiteral("severity"), int(message.severity));
	retVal.insert(QStringLiteral("actor"), ObjectLinkToJson(message.actor));
	retVal.insert(QStringLiteral("subject"), ObjectLinkToJson(message.subject));
	retVal.insert(QStringLiteral("body"), message.body);
	retVal.insert(QStringLiteral("arguments"), arguments);
	retVal.insert(QStringLiteral("groupKey"), QString::fromUtf8(message.groupKey));
	retVal.insert(QStringLiteral("dedupKey"), QString::fromUtf8(message.dedupKey));

	return retVal;
}


/**
	The audience gets no product here: the receiving server sends to its own.
*/
inline bool RelayedNotificationFromJson(const QJsonObject& object, RelayedNotification& notification)
{
	const QString operation = object.value(QStringLiteral("operation")).toString();
	if (operation == QLatin1String("withdraw")){
		notification.operation = RelayedNotification::O_WITHDRAW;
	}
	else if (operation == QLatin1String("send")){
		notification.operation = RelayedNotification::O_SEND;
	}
	else{
		return false;
	}

	notification.audience.tenantId = object.value(QStringLiteral("tenantId")).toString().toUtf8();
	for (const QJsonValue& userId : object.value(QStringLiteral("userIds")).toArray()){
		notification.audience.userIds.append(userId.toString().toUtf8());
	}

	if (notification.operation == RelayedNotification::O_WITHDRAW){
		notification.groupKey = object.value(QStringLiteral("groupKey")).toString().toUtf8();

		return !notification.groupKey.isEmpty();
	}

	imtnotify::INotificationSender::Message& message = notification.message;
	message.typeId = object.value(QStringLiteral("typeId")).toString().toUtf8();
	message.severity = istd::IInformationProvider::InformationCategory(object.value(QStringLiteral("severity")).toInt());
	message.actor = ObjectLinkFromJson(object.value(QStringLiteral("actor")).toObject());
	message.subject = ObjectLinkFromJson(object.value(QStringLiteral("subject")).toObject());
	message.body = object.value(QStringLiteral("body")).toString();
	message.groupKey = object.value(QStringLiteral("groupKey")).toString().toUtf8();
	message.dedupKey = object.value(QStringLiteral("dedupKey")).toString().toUtf8();

	for (const QJsonValue& argumentValue : object.value(QStringLiteral("arguments")).toArray()){
		const QJsonObject argumentObject = argumentValue.toObject();
		imtnotify::NotificationArgument argument;
		argument.id = argumentObject.value(QStringLiteral("id")).toString().toUtf8();
		argument.kind = imtnotify::NotificationArgument::Kind(argumentObject.value(QStringLiteral("kind")).toInt());
		argument.value = argumentObject.value(QStringLiteral("value")).toString();
		argument.objectId = argumentObject.value(QStringLiteral("objectId")).toString().toUtf8();
		argument.objectTypeId = argumentObject.value(QStringLiteral("objectTypeId")).toString().toUtf8();
		message.arguments.append(argument);
	}

	return !message.typeId.isEmpty() && !notification.audience.userIds.isEmpty();
}


} // namespace imtnotifygql


