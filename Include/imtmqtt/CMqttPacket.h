// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>


namespace imtmqtt
{


/**
	Base of the MQTT control packets.
	The packets PINGREQ, PINGRESP and DISCONNECT have no data and are objects of this class.
	The packet classes describe the packets as the broker uses them and do not depend on the protocol level:
	a codec (IMqttPacketCodec) turns them into the bytes of one protocol level and back.
*/
class CMqttPacket
{
public:
	/**
		Type of the control packet, the value of the 4 high bits of the first byte (MQTT 3.1.1, section 2.2.1).
	*/
	enum PacketType
	{
		PT_CONNECT = 1,
		PT_CONNACK = 2,
		PT_PUBLISH = 3,
		PT_PUBACK = 4,
		PT_PUBREC = 5,
		PT_PUBREL = 6,
		PT_PUBCOMP = 7,
		PT_SUBSCRIBE = 8,
		PT_SUBACK = 9,
		PT_UNSUBSCRIBE = 10,
		PT_UNSUBACK = 11,
		PT_PINGREQ = 12,
		PT_PINGRESP = 13,
		PT_DISCONNECT = 14
	};

	/**
		Protocol level of the CONNECT packet (MQTT 3.1.1, section 3.1.2.2).
	*/
	enum ProtocolLevel
	{
		PL_MQTT_311 = 4,
		PL_MQTT_50 = 5
	};

	explicit CMqttPacket(PacketType packetType);
	virtual ~CMqttPacket();

	PacketType GetPacketType() const;

private:
	PacketType m_packetType;
};


using CMqttPacketUniquePtr = std::unique_ptr<CMqttPacket>;


} // namespace imtmqtt

