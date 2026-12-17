// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtmqtt/CMqttClientInfo.h>
#include <imtmqtt/CMqttMessage.h>


namespace imtmqtt
{


/**
	Receiver of the messages that the clients publish: the place where the application takes them, for example to write
	them to a database.
	The broker calls it once for each message, in the worker thread of the publishing client, before the message goes to
	the subscribers. An implementation must be thread-safe. The call holds up only the publishing client.
	A message that a client repeats (QoS 1 after a reconnection) may come again: the receiver must tolerate duplicates.
*/
class IMqttMessageSink: virtual public istd::IPolymorphic
{
public:
	enum SinkResult
	{
		/**
			The message is taken, for example written to the database.
		*/
		SR_ACCEPTED,

		/**
			The message is not for this receiver. The broker treats it as delivered.
		*/
		SR_IGNORED,

		/**
			The message is for this receiver, but it could not be taken, for example the database fails.
			If the broker acknowledges only taken messages (CMqttBrokerConfig::isAckAfterSink), it closes the connection
			without the acknowledgement, so the client sends the message again after it reconnects.
		*/
		SR_FAILED
	};

	virtual SinkResult ProcessMessage(const CMqttClientInfo& clientInfo, const CMqttMessage& message) const = 0;
};


} // namespace imtmqtt

