// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttAckPacket.h>


namespace imtmqtt
{


// public methods

CMqttAckPacket::CMqttAckPacket(PacketType packetType, quint16 packetId)
	:CMqttPacket(packetType),
	m_packetId(packetId)
{
	Q_ASSERT(
				(packetType == PT_PUBACK) ||
				(packetType == PT_PUBREC) ||
				(packetType == PT_PUBREL) ||
				(packetType == PT_PUBCOMP) ||
				(packetType == PT_UNSUBACK));
}


quint16 CMqttAckPacket::GetPacketId() const
{
	return m_packetId;
}


void CMqttAckPacket::SetPacketId(quint16 packetId)
{
	m_packetId = packetId;
}


} // namespace imtmqtt

