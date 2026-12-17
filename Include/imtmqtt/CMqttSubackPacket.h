// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QList>

// ImtCore includes
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


/**
	SUBACK packet (MQTT 3.1.1, section 3.9).
	It has one return code for each subscription of the SUBSCRIBE packet, in the same order.
*/
class CMqttSubackPacket: public CMqttPacket
{
public:
	/**
		Return code of a refused subscription. Otherwise the return code is the granted QoS: 0, 1 or 2.
	*/
	static const int s_failureReturnCode = 0x80;

	CMqttSubackPacket();
	CMqttSubackPacket(quint16 packetId, const QList<int>& returnCodes);

	quint16 GetPacketId() const;
	void SetPacketId(quint16 packetId);

	const QList<int>& GetReturnCodes() const;
	void SetReturnCodes(const QList<int>& returnCodes);

private:
	quint16 m_packetId;
	QList<int> m_returnCodes;
};


} // namespace imtmqtt

