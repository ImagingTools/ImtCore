// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtmqtt/CMqttClientInfo.h>


namespace imtmqtt
{


// public methods

CMqttClientInfo::CMqttClientInfo()
	:m_hasUserName(false),
	m_peerPort(0),
	m_protocolLevel(0),
	m_isCleanSession(true),
	m_keepAliveSec(0),
	m_isTls(false)
{
}


const QByteArray& CMqttClientInfo::GetClientId() const
{
	return m_clientId;
}


void CMqttClientInfo::SetClientId(const QByteArray& clientId)
{
	m_clientId = clientId;
}


bool CMqttClientInfo::HasUserName() const
{
	return m_hasUserName;
}


const QByteArray& CMqttClientInfo::GetUserName() const
{
	return m_userName;
}


void CMqttClientInfo::SetUserName(const QByteArray& userName)
{
	m_userName = userName;
	m_hasUserName = true;
}


void CMqttClientInfo::ClearUserName()
{
	m_userName.clear();
	m_hasUserName = false;
}


const QString& CMqttClientInfo::GetPeerAddress() const
{
	return m_peerAddress;
}


void CMqttClientInfo::SetPeerAddress(const QString& peerAddress)
{
	m_peerAddress = peerAddress;
}


int CMqttClientInfo::GetPeerPort() const
{
	return m_peerPort;
}


void CMqttClientInfo::SetPeerPort(int peerPort)
{
	m_peerPort = peerPort;
}


int CMqttClientInfo::GetProtocolLevel() const
{
	return m_protocolLevel;
}


void CMqttClientInfo::SetProtocolLevel(int protocolLevel)
{
	m_protocolLevel = protocolLevel;
}


bool CMqttClientInfo::IsCleanSession() const
{
	return m_isCleanSession;
}


void CMqttClientInfo::SetCleanSession(bool isCleanSession)
{
	m_isCleanSession = isCleanSession;
}


int CMqttClientInfo::GetKeepAliveSec() const
{
	return m_keepAliveSec;
}


void CMqttClientInfo::SetKeepAliveSec(int keepAliveSec)
{
	m_keepAliveSec = keepAliveSec;
}


bool CMqttClientInfo::IsTls() const
{
	return m_isTls;
}


void CMqttClientInfo::SetTls(bool isTls)
{
	m_isTls = isTls;
}


} // namespace imtmqtt

