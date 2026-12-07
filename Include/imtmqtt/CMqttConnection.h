// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QObject>

// ACF includes
#include <ilog/CLoggerBase.h>

// ImtCore includes
#include <imtmqtt/CMqttClientInfo.h>
#include <imtmqtt/CMqttSession.h>


class QTcpSocket;


namespace imtmqtt
{


class CMqttBroker;


/**
	One MQTT connection: the state machine of the protocol on one socket.
	The connection lives in the worker thread of its socket and owns the socket. It reads the frames
	(CMqttStreamFramer), picks the codec by the protocol level of CONNECT, decodes the packets, calls the broker,
	and writes the answers and the messages of its session. Its rules are the transition table of Docs/Mqtt/Design.md.
	The connection destroys itself (deleteLater) after its socket is closed and the broker is told.
	Only the slots FlushOutgoing() and Close() may be called from other threads, and only as queued calls.
*/
class CMqttConnection: public QObject, public ilog::CLoggerBase
{
	Q_OBJECT
public:
	enum State
	{
		/**
			The socket is open, CONNECT has not come yet.
		*/
		S_AWAIT_CONNECT,

		/**
			CONNECT is accepted.
		*/
		S_CONNECTED,

		/**
			The connection is closing or closed; no packet is read or sent any more.
		*/
		S_CLOSED
	};

	enum CloseReason
	{
		CR_CLIENT_DISCONNECT,
		CR_NETWORK_ERROR,
		CR_PROTOCOL_ERROR,
		CR_CONNECT_REFUSED,
		CR_CONNECT_TIMEOUT,
		CR_KEEP_ALIVE_TIMEOUT,
		CR_TAKEN_OVER,
		CR_PUBLISH_NOT_AUTHORIZED,
		CR_SINK_FAILED,
		CR_SLOW_CLIENT,
		CR_SHUTDOWN
	};
	Q_ENUM(CloseReason)

	/**
		\param socketPtr	Connected socket; the connection becomes its parent.
		\param broker		Broker; it lives longer than all its connections.
	*/
	CMqttConnection(QTcpSocket* socketPtr, CMqttBroker& broker);
	~CMqttConnection() override;

	State GetState() const;

	/**
		Get the client of the connection. It is set once when CONNECT is accepted and is not changed afterwards,
		so it can be read from any thread after the connection is registered in the broker.
	*/
	const CMqttClientInfo& GetClientInfo() const;

public Q_SLOTS:
	/**
		Send what the session has to send now (CMqttSession::TakeMessagesToSend()).
		The broker calls it as a queued call after it put a message into the session.
	*/
	void FlushOutgoing();

	/**
		Close the connection without DISCONNECT from the client, so the will message is published.
		\param closeReason	One of CloseReason, for the log.
	*/
	void Close(int closeReason);

private:
	/**
		Implementation data: the socket, the framer, the codec, the session, the timers.
		The implementation may change the private part freely, also add private slots.
	*/
	struct Data;

	std::unique_ptr<Data> m_dataPtr;
};


} // namespace imtmqtt

