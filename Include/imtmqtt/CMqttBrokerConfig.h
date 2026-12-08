// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


namespace imtmqtt
{


/**
	Limits and behaviour of the broker. CMqttBrokerComp fills it from its attributes.
	The value 0 of a limit turns the limit off, where this is said.
*/
struct CMqttBrokerConfig
{
	/**
		Number of the worker threads that serve the connections. At least 1.
	*/
	int threadCount = 4;

	/**
		Largest number of the open network connections. A connection over the limit is closed at once. 0 - no limit.
	*/
	int maxConnections = 10000;

	/**
		Largest size of a whole packet in bytes, the fixed header included. A larger packet closes the connection.
	*/
	int maxPacketSize = 262144;

	/**
		Largest number of the messages of QoS 1 and 2 that are sent to a client and not yet acknowledged.
		The next messages wait in the queue of the session.
	*/
	int maxInflightMessages = 20;

	/**
		Largest number of the messages that wait in the queue of a session. A message over the limit is dropped and logged.
	*/
	int maxQueuedMessages = 1000;

	/**
		Time from the opening of the connection to the CONNECT packet, in milliseconds. The TLS handshake is included.
		A client that does not send CONNECT in time is disconnected.
	*/
	int connectTimeoutMs = 10000;

	/**
		Largest length of the client id in bytes. A longer one gets the CONNACK return code 2.
		The standard demands at least 23 bytes (MQTT 3.1.1, section 3.1.3.1).
	*/
	int maxClientIdLength = 256;

	/**
		Largest amount of the unsent data of a connection in bytes. A client that does not read its data so long
		is disconnected, so that a slow client cannot fill the memory. 0 - no limit.
	*/
	int maxWriteBufferSize = 4194304;

	/**
		Lifetime of the stored session of a disconnected client (clean session 0), in seconds.
		MQTT 3.1.1 keeps such a session forever; the limit protects the memory from the clients that never come back.
		0 - no limit.
	*/
	int sessionExpirySec = 604800;

	/**
		If set, a PUBLISH of QoS 1 or 2 is acknowledged only after the message sink took the message
		(IMqttMessageSink::SR_ACCEPTED or SR_IGNORED). If the sink fails, the connection is closed without the
		acknowledgement, so the client sends the message again. If not set, the message is acknowledged before it goes to the sink.
	*/
	bool isAckAfterSink = true;

	/**
		If set, a client without a user name may connect when there is no authenticator, or the authenticator accepts it.
		If not set, a CONNECT without a user name gets the CONNACK return code 5.
	*/
	bool isAnonymousAllowed = false;

	/**
		Reject unsafe startup configurations. Requires ACK-after-sink, no session expiry,
		a common atomic recovery-capable session/retained store and an idempotent sink if used.
		Not a guarantee of application-level exactly-once for QoS 1 or clean sessions.
	*/
	bool isDurableStorageRequired = false;
};


} // namespace imtmqtt

