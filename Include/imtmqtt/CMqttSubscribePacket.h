// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QList>

// ImtCore includes
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


/**
	SUBSCRIBE packet (MQTT 3.1.1, section 3.8).
	The order of the subscriptions is kept: the SUBACK answers them in the same order.
*/
class CMqttSubscribePacket: public CMqttPacket
{
public:
	/**
		One topic filter of the packet and the maximum QoS that the client asks for it.
	*/
	struct Subscription
	{
		QByteArray topicFilter;
		int qos = 0;

		bool operator==(const Subscription& other) const;
	};

	using SubscriptionList = QList<Subscription>;

	CMqttSubscribePacket();
	CMqttSubscribePacket(quint16 packetId, const SubscriptionList& subscriptions);

	quint16 GetPacketId() const;
	void SetPacketId(quint16 packetId);

	const SubscriptionList& GetSubscriptions() const;
	void SetSubscriptions(const SubscriptionList& subscriptions);

private:
	quint16 m_packetId;
	SubscriptionList m_subscriptions;
};


} // namespace imtmqtt

