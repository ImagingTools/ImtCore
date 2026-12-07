// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttSubscribePacket.h>


namespace imtmqtt
{


// public methods of the embedded struct Subscription

bool CMqttSubscribePacket::Subscription::operator==(const Subscription& other) const
{
	return (topicFilter == other.topicFilter) && (qos == other.qos);
}


// public methods

CMqttSubscribePacket::CMqttSubscribePacket()
	:CMqttSubscribePacket(0, SubscriptionList())
{
}


CMqttSubscribePacket::CMqttSubscribePacket(quint16 packetId, const SubscriptionList& subscriptions)
	:CMqttPacket(PT_SUBSCRIBE),
	m_packetId(packetId),
	m_subscriptions(subscriptions)
{
}


quint16 CMqttSubscribePacket::GetPacketId() const
{
	return m_packetId;
}


void CMqttSubscribePacket::SetPacketId(quint16 packetId)
{
	m_packetId = packetId;
}


const CMqttSubscribePacket::SubscriptionList& CMqttSubscribePacket::GetSubscriptions() const
{
	return m_subscriptions;
}


void CMqttSubscribePacket::SetSubscriptions(const SubscriptionList& subscriptions)
{
	m_subscriptions = subscriptions;
}


} // namespace imtmqtt

