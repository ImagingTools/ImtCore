// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttSubackPacket.h>


namespace imtmqtt
{


// public methods

CMqttSubackPacket::CMqttSubackPacket()
	:CMqttSubackPacket(0, QList<int>())
{
}


CMqttSubackPacket::CMqttSubackPacket(quint16 packetId, const QList<int>& returnCodes)
	:CMqttPacket(PT_SUBACK),
	m_packetId(packetId),
	m_returnCodes(returnCodes)
{
}


quint16 CMqttSubackPacket::GetPacketId() const
{
	return m_packetId;
}


void CMqttSubackPacket::SetPacketId(quint16 packetId)
{
	m_packetId = packetId;
}


const QList<int>& CMqttSubackPacket::GetReturnCodes() const
{
	return m_returnCodes;
}


void CMqttSubackPacket::SetReturnCodes(const QList<int>& returnCodes)
{
	m_returnCodes = returnCodes;
}


} // namespace imtmqtt

