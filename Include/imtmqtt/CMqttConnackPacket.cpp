// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttConnackPacket.h>


namespace imtmqtt
{


// public methods

CMqttConnackPacket::CMqttConnackPacket()
	:CMqttConnackPacket(RC_ACCEPTED, false)
{
}


CMqttConnackPacket::CMqttConnackPacket(ReturnCode returnCode, bool isSessionPresent)
	:CMqttPacket(PT_CONNACK),
	m_returnCode(returnCode),
	m_isSessionPresent(isSessionPresent)
{
}


CMqttConnackPacket::ReturnCode CMqttConnackPacket::GetReturnCode() const
{
	return m_returnCode;
}


void CMqttConnackPacket::SetReturnCode(ReturnCode returnCode)
{
	m_returnCode = returnCode;
}


bool CMqttConnackPacket::IsSessionPresent() const
{
	return m_isSessionPresent;
}


void CMqttConnackPacket::SetSessionPresent(bool isSessionPresent)
{
	m_isSessionPresent = isSessionPresent;
}


} // namespace imtmqtt

