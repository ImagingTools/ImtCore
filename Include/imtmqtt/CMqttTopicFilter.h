// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>


namespace imtmqtt
{


/**
	Rules of the topic names and the topic filters (MQTT 3.1.1, section 4.7).
	The values are the UTF-8 bytes of the packet; the UTF-8 itself is checked by the codec.
*/
class CMqttTopicFilter
{
public:
	/**
		Check the topic name of a PUBLISH packet: 1 to 65535 bytes, no wildcard characters '+' and '#'.
	*/
	static bool IsValidTopicName(const QByteArray& topicName);

	/**
		Check a topic filter of a SUBSCRIBE or an UNSUBSCRIBE packet: 1 to 65535 bytes; '+' takes a whole level;
		'#' takes a whole level and is the last character.
	*/
	static bool IsValidTopicFilter(const QByteArray& topicFilter);

	/**
		Tell whether a valid topic filter matches a valid topic name.
		- '+' matches exactly one level, also an empty one;
		- '#' matches its parent level and any number of levels below it: "sport/#" matches "sport" and "sport/a/b";
		- a filter that starts with a wildcard does not match a topic name that starts with '$'.
	*/
	static bool IsMatch(const QByteArray& topicFilter, const QByteArray& topicName);
};


} // namespace imtmqtt

