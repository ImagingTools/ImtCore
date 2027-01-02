// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttConnectPacket.h>


namespace imtmqtt
{


// public methods

CMqttConnectPacket::CMqttConnectPacket()
	:CMqttPacket(PT_CONNECT),
	m_protocolName(QByteArrayLiteral("MQTT")),
	m_protocolLevel(PL_MQTT_311),
	m_isCleanSession(true),
	m_keepAliveSec(0),
	m_hasWill(false),
	m_hasUserName(false),
	m_hasPassword(false)
{
}


const QByteArray& CMqttConnectPacket::GetProtocolName() const
{
	return m_protocolName;
}


void CMqttConnectPacket::SetProtocolName(const QByteArray& protocolName)
{
	m_protocolName = protocolName;
}


int CMqttConnectPacket::GetProtocolLevel() const
{
	return m_protocolLevel;
}


void CMqttConnectPacket::SetProtocolLevel(int protocolLevel)
{
	m_protocolLevel = protocolLevel;
}


bool CMqttConnectPacket::IsCleanSession() const
{
	return m_isCleanSession;
}


void CMqttConnectPacket::SetCleanSession(bool isCleanSession)
{
	m_isCleanSession = isCleanSession;
}


int CMqttConnectPacket::GetKeepAliveSec() const
{
	return m_keepAliveSec;
}


void CMqttConnectPacket::SetKeepAliveSec(int keepAliveSec)
{
	m_keepAliveSec = keepAliveSec;
}


const QByteArray& CMqttConnectPacket::GetClientId() const
{
	return m_clientId;
}


void CMqttConnectPacket::SetClientId(const QByteArray& clientId)
{
	m_clientId = clientId;
}


bool CMqttConnectPacket::HasWill() const
{
	return m_hasWill;
}


const CMqttMessage& CMqttConnectPacket::GetWill() const
{
	return m_will;
}


void CMqttConnectPacket::SetWill(const CMqttMessage& will)
{
	m_will = will;
	m_hasWill = true;
}


void CMqttConnectPacket::ClearWill()
{
	m_will = CMqttMessage();
	m_hasWill = false;
}


bool CMqttConnectPacket::HasUserName() const
{
	return m_hasUserName;
}


const QByteArray& CMqttConnectPacket::GetUserName() const
{
	return m_userName;
}


void CMqttConnectPacket::SetUserName(const QByteArray& userName)
{
	m_userName = userName;
	m_hasUserName = true;
}


void CMqttConnectPacket::ClearUserName()
{
	m_userName.clear();
	m_hasUserName = false;
}


bool CMqttConnectPacket::HasPassword() const
{
	return m_hasPassword;
}


const QByteArray& CMqttConnectPacket::GetPassword() const
{
	return m_password;
}


void CMqttConnectPacket::SetPassword(const QByteArray& password)
{
	m_password = password;
	m_hasPassword = true;
}


void CMqttConnectPacket::ClearPassword()
{
	m_password.clear();
	m_hasPassword = false;
}


} // namespace imtmqtt

