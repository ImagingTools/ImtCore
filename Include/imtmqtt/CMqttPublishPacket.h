// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtmqtt/CMqttMessage.h>
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


/**
	PUBLISH packet (MQTT 3.1.1, section 3.3).
	The topic, the payload, the QoS and the retain flag are kept in the message.
*/
class CMqttPublishPacket: public CMqttPacket
{
public:
	CMqttPublishPacket();
	CMqttPublishPacket(
				const CMqttMessage& message,
				quint16 packetId = 0,
				bool isDuplicate = false);

	const CMqttMessage& GetApplicationMessage() const;
	void SetApplicationMessage(const CMqttMessage& message);

	/**
		Packet identifier. It is present only in the packets of QoS 1 and 2 and is never 0 there.
	*/
	quint16 GetPacketId() const;
	void SetPacketId(quint16 packetId);

	/**
		DUP flag: the packet is a repeated delivery. It is always false for QoS 0.
	*/
	bool IsDuplicate() const;
	void SetDuplicate(bool isDuplicate);

private:
	CMqttMessage m_message;
	quint16 m_packetId;
	bool m_isDuplicate;
};


} // namespace imtmqtt

