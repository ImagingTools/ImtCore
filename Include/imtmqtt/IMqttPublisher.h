// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtmqtt/CMqttMessage.h>


namespace imtmqtt
{


/**
	Publication of a message by the server itself, for example a command to a device.
	The message goes to the subscribers and, if it has the retain flag, to the retained messages. It does not go to the
	message sink (IMqttMessageSink), which takes only the messages of the clients.
	The method can be called from any thread.
*/
class IMqttPublisher: virtual public istd::IPolymorphic
{
public:
	/**
		\return False if the topic name is not valid or the broker is not running; the message is dropped then.
				True does not mean that a subscriber got the message: there may be none.
	*/
	virtual bool PublishMessage(const CMqttMessage& message) = 0;
};


} // namespace imtmqtt

