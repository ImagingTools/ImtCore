// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>

// ACF includes
#include <istd/IPolymorphic.h>

// ImtCore includes
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


/**
	Conversion of the packets to the bytes of one protocol level and back.
	A codec has no state, so one object serves all connections and all threads.
	It encodes and decodes all 14 packet types in both directions: the broker decodes what clients send, and the
	tests and the simulated clients decode what the broker sends. Which packets a side may send is checked by the
	connection, not by the codec.
*/
class IMqttPacketCodec: virtual public istd::IPolymorphic
{
public:
	/**
		Get the protocol level of the codec, see CMqttPacket::ProtocolLevel.
	*/
	virtual int GetProtocolLevel() const = 0;

	/**
		Decode one whole packet: the fixed header, the variable header and the payload, as CMqttStreamFramer gives it.
		Every rule of the packet format is checked: the reserved flags, the remaining length, the UTF-8 strings,
		the packet identifiers that must not be 0, the QoS values, the non-empty lists of SUBSCRIBE and UNSUBSCRIBE.
		\param errorText	Reason of a failure for the log.
		\return Packet of the matching class, or null if the bytes are not a valid packet. The connection must then be closed.
	*/
	virtual CMqttPacketUniquePtr DecodePacket(const QByteArray& frame, QString& errorText) const = 0;

	/**
		Encode a packet.
		\return Bytes of the packet, or an empty array if the packet cannot be encoded, for example a string is longer
				than 65535 bytes or the packet would be larger than the largest remaining length.
	*/
	virtual QByteArray EncodePacket(const CMqttPacket& packet) const = 0;
};


} // namespace imtmqtt

