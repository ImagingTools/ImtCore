// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtmqtt/CMqttMessage.h>
#include <imtmqtt/CMqttPacket.h>


namespace imtmqtt
{


/**
	CONNECT packet (MQTT 3.1.1, section 3.1).
	The will message is kept as a CMqttMessage: its topic, payload, QoS and retain flag come from the connect flags
	and the payload of the packet.
*/
class CMqttConnectPacket: public CMqttPacket
{
public:
	CMqttConnectPacket();

	/**
		Protocol name, "MQTT" for the levels 4 and 5.
	*/
	const QByteArray& GetProtocolName() const;
	void SetProtocolName(const QByteArray& protocolName);

	/**
		Protocol level, see CMqttPacket::ProtocolLevel.
	*/
	int GetProtocolLevel() const;
	void SetProtocolLevel(int protocolLevel);

	bool IsCleanSession() const;
	void SetCleanSession(bool isCleanSession);

	/**
		Keep alive interval in seconds, 0..65535. 0 turns the keep alive off.
	*/
	int GetKeepAliveSec() const;
	void SetKeepAliveSec(int keepAliveSec);

	const QByteArray& GetClientId() const;
	void SetClientId(const QByteArray& clientId);

	bool HasWill() const;
	const CMqttMessage& GetWill() const;
	void SetWill(const CMqttMessage& will);
	void ClearWill();

	bool HasUserName() const;
	const QByteArray& GetUserName() const;
	void SetUserName(const QByteArray& userName);
	void ClearUserName();

	/**
		Password is binary data, not a UTF-8 string (MQTT 3.1.1, section 3.1.3.5).
	*/
	bool HasPassword() const;
	const QByteArray& GetPassword() const;
	void SetPassword(const QByteArray& password);
	void ClearPassword();

private:
	QByteArray m_protocolName;
	int m_protocolLevel;
	bool m_isCleanSession;
	int m_keepAliveSec;
	QByteArray m_clientId;
	bool m_hasWill;
	CMqttMessage m_will;
	bool m_hasUserName;
	QByteArray m_userName;
	bool m_hasPassword;
	QByteArray m_password;
};


} // namespace imtmqtt

