// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtmqtt/IMqttPacketCodec.h>


namespace imtmqtt
{


/**
	Codec of MQTT 3.1.1 (OASIS Standard, 29 October 2014), protocol level 4.
	Decoding checks the rules of chapter 3 of the standard that concern the bytes of one packet:
	- the reserved bits of the fixed header: 0010 for PUBREL, SUBSCRIBE and UNSUBSCRIBE, 0000 for the others except PUBLISH;
	- PUBLISH: QoS 3 is malformed; DUP must be 0 for QoS 0; the topic name is a valid UTF-8 string without wildcards
	  (CMqttTopicFilter::IsValidTopicName); the packet identifier of QoS 1 and 2 is not 0;
	- CONNECT: the protocol name "MQTT"; the reserved connect flag is 0; the will flags are consistent (will QoS and will
	  retain are 0 without the will flag; will QoS is not 3); the password flag needs the user name flag; the client id,
	  the will topic and the user name are valid UTF-8 strings; the will topic is a valid topic name;
	- SUBSCRIBE: at least one topic filter; each filter is a valid UTF-8 string and a valid topic filter; the requested
	  QoS byte has its 6 upper bits 0 and the value 0..2;
	- UNSUBSCRIBE: at least one valid topic filter;
	- the remaining length equals the length of the content: no missing and no extra bytes.
	The CONNECT of another protocol level is decoded as far as the protocol level, so that the connection can answer it
	with the return code 1; see CMqttStreamFramer::GetConnectProtocolLevel.
*/
class CMqttPacketCodec311: virtual public IMqttPacketCodec
{
public:
	// reimplemented (imtmqtt::IMqttPacketCodec)
	virtual int GetProtocolLevel() const override;
	virtual CMqttPacketUniquePtr DecodePacket(const QByteArray& frame, QString& errorText) const override;
	virtual QByteArray EncodePacket(const CMqttPacket& packet) const override;
};


} // namespace imtmqtt

