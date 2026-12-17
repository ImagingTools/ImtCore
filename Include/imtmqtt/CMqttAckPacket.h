// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QtGlobal>

// ImtCore includes
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


/**
	Packet that carries only a packet identifier: PUBACK, PUBREC, PUBREL, PUBCOMP or UNSUBACK
	(MQTT 3.1.1, sections 3.4 to 3.7 and 3.11).
*/
class CMqttAckPacket: public CMqttPacket
{
public:
	/**
		\param packetType	One of PT_PUBACK, PT_PUBREC, PT_PUBREL, PT_PUBCOMP and PT_UNSUBACK.
	*/
	CMqttAckPacket(PacketType packetType, quint16 packetId);

	quint16 GetPacketId() const;
	void SetPacketId(quint16 packetId);

private:
	quint16 m_packetId;
};


} // namespace imtmqtt

