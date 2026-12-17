// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttUnsubscribePacket.h>


namespace imtmqtt
{


// public methods

CMqttUnsubscribePacket::CMqttUnsubscribePacket()
	:CMqttUnsubscribePacket(0, QByteArrayList())
{
}


CMqttUnsubscribePacket::CMqttUnsubscribePacket(quint16 packetId, const QByteArrayList& topicFilters)
	:CMqttPacket(PT_UNSUBSCRIBE),
	m_packetId(packetId),
	m_topicFilters(topicFilters)
{
}


quint16 CMqttUnsubscribePacket::GetPacketId() const
{
	return m_packetId;
}


void CMqttUnsubscribePacket::SetPacketId(quint16 packetId)
{
	m_packetId = packetId;
}


const QByteArrayList& CMqttUnsubscribePacket::GetTopicFilters() const
{
	return m_topicFilters;
}


void CMqttUnsubscribePacket::SetTopicFilters(const QByteArrayList& topicFilters)
{
	m_topicFilters = topicFilters;
}


} // namespace imtmqtt

