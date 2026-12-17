// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>


namespace imtmqtt
{


/**
	What the broker knows of a connected client. It is given to the authenticator, the authorizer and the message sink.
	The client id and the user name are the UTF-8 bytes of the CONNECT packet.
*/
class CMqttClientInfo
{
public:
	CMqttClientInfo();

	const QByteArray& GetClientId() const;
	void SetClientId(const QByteArray& clientId);

	/**
		Tells whether the CONNECT packet had a user name. An empty user name is a valid one.
	*/
	bool HasUserName() const;
	const QByteArray& GetUserName() const;
	void SetUserName(const QByteArray& userName);
	void ClearUserName();

	/**
		Address of the remote side as text, for the log and for the rules of the application.
	*/
	const QString& GetPeerAddress() const;
	void SetPeerAddress(const QString& peerAddress);

	int GetPeerPort() const;
	void SetPeerPort(int peerPort);

	/**
		Protocol level of the CONNECT packet: 4 for MQTT 3.1.1, 5 for MQTT 5.0.
	*/
	int GetProtocolLevel() const;
	void SetProtocolLevel(int protocolLevel);

	bool IsCleanSession() const;
	void SetCleanSession(bool isCleanSession);

	/**
		Keep alive interval of the client in seconds. 0 means that the client does not use it.
	*/
	int GetKeepAliveSec() const;
	void SetKeepAliveSec(int keepAliveSec);

	bool IsTls() const;
	void SetTls(bool isTls);

private:
	QByteArray m_clientId;
	QByteArray m_userName;
	bool m_hasUserName;
	QString m_peerAddress;
	int m_peerPort;
	int m_protocolLevel;
	bool m_isCleanSession;
	int m_keepAliveSec;
	bool m_isTls;
};


} // namespace imtmqtt

