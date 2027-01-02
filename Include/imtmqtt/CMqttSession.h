// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QMutex>
#include <QtCore/QSet>

// ImtCore includes
#include <imtmqtt/CMqttMessage.h>


namespace imtmqtt
{


/**
	Session state of one client (MQTT 3.1.1, section 4.1): the subscriptions, the will, the messages to the client that
	wait or are not acknowledged yet, and the packet identifiers of the received QoS 2 messages that are not released yet.
	The session has no network and no timers: the connection asks it what to send and reports the acknowledgements.
	All public methods are thread-safe: the broker adds messages from the threads of other clients.

	Outgoing messages (server to client), MQTT 3.1.1, section 4.3:
	- EnqueueMessage() puts a message into the queue (first in, first out);
	- TakeMessagesToSend() takes from the head of the queue while the number of the unacknowledged messages of QoS 1 and 2
	  is below the limit; each message of QoS 1 or 2 gets a free packet identifier and becomes unacknowledged.
	  A message of QoS 0 is taken without a packet identifier and is forgotten. The order of the queue is kept: a message
	  of QoS 0 behind a waiting message of QoS 1 waits too;
	- QoS 1: AcknowledgePuback() ends the message;
	- QoS 2: AcknowledgePubrec() moves the message to the state "released", the connection sends PUBREL;
	  AcknowledgePubcomp() ends it;
	- after a reconnection of a stored session (clean session 0), GetMessagesToResend() gives the unacknowledged
	  messages with the DUP flag, and GetPacketIdsToRelease() the packet identifiers whose PUBREL must be sent again.

	Incoming messages of QoS 2 (client to server), method B of the standard (figure 4.3): the message goes to the
	subscribers when its PUBLISH comes; the packet identifier is kept until PUBREL, so that a repeated PUBLISH is not
	delivered twice.
*/
class CMqttSession
{
public:
	/**
		Message to send to the client.
	*/
	struct OutgoingMessage
	{
		/**
			Packet identifier; 0 for QoS 0.
		*/
		quint16 packetId = 0;

		CMqttMessage message;

		/**
			DUP flag of the PUBLISH packet.
		*/
		bool isDuplicate = false;
	};

	enum EnqueueResult
	{
		/**
			The message is in the queue.
		*/
		ER_QUEUED,

		/**
			The message of QoS 0 is dropped because the client is offline (MQTT 3.1.1, section 3.1.2.4).
		*/
		ER_DROPPED_OFFLINE,

		/**
			The message is dropped because the queue is full.
		*/
		ER_DROPPED_QUEUE_FULL
	};

	/**
		\param maxInflightMessages	Largest number of the unacknowledged messages of QoS 1 and 2, at least 1.
		\param maxQueuedMessages	Largest number of the messages in the queue, at least 1.
	*/
	CMqttSession(
				const QByteArray& clientId,
				bool isCleanSession,
				int maxInflightMessages,
				int maxQueuedMessages);
	~CMqttSession();

	const QByteArray& GetClientId() const;
	bool IsCleanSession() const;

	/**
		Online state: whether the client of the session is connected now. A new session is offline.
	*/
	bool IsOnline() const;
	void SetOnline(bool isOnline);

	/**
		Time of the last disconnection in milliseconds since the epoch, for the expiry of stored sessions; 0 while online.
		SetOnline(false) sets it to the current time.
	*/
	qint64 GetOfflineSinceMs() const;

	// Subscriptions. The session keeps its own list; the routing index of the broker is CMqttSubscriptionTree.
	void SetSubscription(const QByteArray& topicFilter, int qos);
	bool RemoveSubscription(const QByteArray& topicFilter);
	QHash<QByteArray, int> GetSubscriptions() const;

	// Will message
	bool HasWill() const;
	CMqttMessage GetWill() const;
	void SetWill(const CMqttMessage& will);
	void ClearWill();

	// Outgoing messages
	/**
		Put a message for the client into the queue. The QoS of the message is the QoS of the delivery: the broker has
		already lowered it to the QoS of the subscription.
		\param commitTicket	Commit ticket of the durable change that created the message (CMqttCommitSequencer);
							0 if the message does not wait for a commit. The queue keeps its order: a message waits
							behind an uncommitted one.
	*/
	EnqueueResult EnqueueMessage(const CMqttMessage& message, quint64 commitTicket = 0);

	/**
		Take the messages that can be sent now, see the class description. Returns nothing while the session is offline.
		\param committedTicket	Largest committed ticket: the queue stops at a message with a larger ticket, so that a
								message is never sent before the change that created it is durable.
	*/
	QList<OutgoingMessage> TakeMessagesToSend(quint64 committedTicket = ~quint64(0));

	/**
		Report PUBACK of a message of QoS 1.
		\return False if no message of QoS 1 waits for PUBACK with this packet identifier; nothing is changed then.
	*/
	bool AcknowledgePuback(quint16 packetId);

	/**
		Report PUBREC of a message of QoS 2. The connection answers with PUBREL.
		\return False if no message of QoS 2 waits for PUBREC with this packet identifier. A repeated PUBREC of a released
				message returns true, so that the connection sends PUBREL again.
	*/
	bool AcknowledgePubrec(quint16 packetId);

	/**
		Report PUBCOMP of a message of QoS 2.
		\return False if no released message has this packet identifier.
	*/
	bool AcknowledgePubcomp(quint16 packetId);

	/**
		Get the unacknowledged messages that wait for PUBACK or PUBREC, with the DUP flag set, in the order of their sending.
	*/
	QList<OutgoingMessage> GetMessagesToResend() const;

	/**
		Get the packet identifiers of the released messages of QoS 2 (PUBREC received, PUBCOMP not yet), in the order of their release.
	*/
	QList<quint16> GetPacketIdsToRelease() const;

	int GetInflightMessageCount() const;
	int GetQueuedMessageCount() const;

	// Incoming messages of QoS 2
	/**
		Keep the packet identifier of a received PUBLISH of QoS 2.
		\return True if the identifier is new: the message must be delivered. False if it is kept already:
				the PUBLISH is a repetition, it is answered with PUBREC again but not delivered.
	*/
	bool RegisterIncomingQos2(quint16 packetId);

	/**
		Forget the packet identifier on PUBREL.
		\return False if the identifier was not kept. The connection answers with PUBCOMP all the same.
	*/
	bool ReleaseIncomingQos2(quint16 packetId);

	/**
		Drop the queue, the unacknowledged messages and the kept identifiers, for example when a client with clean session 1
		takes the client id of the session. The subscriptions and the will are kept.
	*/
	void ClearMessages();

	// Durable state only. Restore validates the version and client id and is atomic.
	QByteArray SaveSnapshot() const;
	bool RestoreSnapshot(const QByteArray& snapshot, qint64 interruptedAtMs = 0);
	bool HasIncomingQos2(quint16 packetId) const;

private:
	/**
		Implementation data. The implementation may change the private part freely.
	*/
	struct Data;

	const QByteArray m_clientId;
	const bool m_isCleanSession;
	std::unique_ptr<Data> m_dataPtr;
	mutable QMutex m_mutex;
};


using CMqttSessionSharedPtr = std::shared_ptr<CMqttSession>;


} // namespace imtmqtt

