// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtmqtt/CMqttMessage.h>


namespace imtmqtt
{


/**
	Storage of the retained messages: the last retained message of each topic (MQTT 3.1.1, section 3.3.1.3).
	The broker calls it from several worker threads, so an implementation must be thread-safe.
*/
class IMqttRetainedStore: virtual public istd::IPolymorphic
{
public:
	/**
		Keep the message as the retained message of its topic, replacing the previous one.
		A message with an empty payload removes the retained message of the topic and is not kept itself.
		\return False if the message is not kept, for example the storage is full.
	*/
	virtual bool SetRetainedMessage(const CMqttMessage& message) = 0;

	/**
		Get the retained messages whose topics match a topic filter (see CMqttTopicFilter::IsMatch).
		The messages have the retain flag set and the QoS with which they were published. The order is not specified.
	*/
	virtual QList<CMqttMessage> GetRetainedMessages(const QByteArray& topicFilter) const = 0;

	// Unlike an empty result, false reports a storage read error.
	virtual bool TryGetRetainedMessages(const QByteArray& topicFilter, QList<CMqttMessage>& messages) const
	{
		messages = GetRetainedMessages(topicFilter);
		return true;
	}

	/**
		Get the number of the kept messages.
	*/
	virtual int GetRetainedMessageCount() const = 0;
};


} // namespace imtmqtt

