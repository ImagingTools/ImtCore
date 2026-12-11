// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttPublishPacket.h>


namespace imtmqtt
{


// public methods

CMqttPublishPacket::CMqttPublishPacket()
	:CMqttPublishPacket(CMqttMessage())
{
}


CMqttPublishPacket::CMqttPublishPacket(
			const CMqttMessage& message,
			quint16 packetId,
			bool isDuplicate)
	:CMqttPacket(PT_PUBLISH),
	m_message(message),
	m_packetId(packetId),
	m_isDuplicate(isDuplicate)
{
}


const CMqttMessage& CMqttPublishPacket::GetApplicationMessage() const
{
	return m_message;
}


void CMqttPublishPacket::SetApplicationMessage(const CMqttMessage& message)
{
	m_message = message;
}


quint16 CMqttPublishPacket::GetPacketId() const
{
	return m_packetId;
}


void CMqttPublishPacket::SetPacketId(quint16 packetId)
{
	m_packetId = packetId;
}


bool CMqttPublishPacket::IsDuplicate() const
{
	return m_isDuplicate;
}


void CMqttPublishPacket::SetDuplicate(bool isDuplicate)
{
	m_isDuplicate = isDuplicate;
}


} // namespace imtmqtt

