// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtmqtt/CMqttClientInfo.h>


namespace imtmqtt
{


/**
	Rights of a connected client on the topics.
	The broker calls it in the worker thread of the client, so an implementation must be thread-safe.
	It is called for every PUBLISH packet of the client, so it must not go to the database for each call.
*/
class IMqttAuthorizer: virtual public istd::IPolymorphic
{
public:
	/**
		Tell whether the client may publish to the topic name.
		A refused PUBLISH closes the connection: MQTT 3.1.1 has no way to refuse a message.
	*/
	virtual bool CanPublish(const CMqttClientInfo& clientInfo, const QByteArray& topicName) const = 0;

	/**
		Tell whether the client may subscribe to the topic filter.
		A refused subscription gets the return code 0x80 in the SUBACK packet, the other subscriptions of the packet are kept.
	*/
	virtual bool CanSubscribe(const CMqttClientInfo& clientInfo, const QByteArray& topicFilter) const = 0;
};


} // namespace imtmqtt

