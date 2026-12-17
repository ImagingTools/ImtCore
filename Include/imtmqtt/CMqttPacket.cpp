// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


// public methods

CMqttPacket::CMqttPacket(PacketType packetType)
	:m_packetType(packetType)
{
}


CMqttPacket::~CMqttPacket()
{
}


CMqttPacket::PacketType CMqttPacket::GetPacketType() const
{
	return m_packetType;
}


} // namespace imtmqtt

