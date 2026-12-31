// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>
#include <vector>

// Qt includes
#include <QtCore/QList>
#include <QtCore/QMutex>

// ImtCore includes
#include <imthttp/CWebSocketRequest.h>
#include <imtbeast/imtbeast.h>
#include <imtbeast/CMessageReservation.h>
#include <imtbeast/IWebSocketSession.h>
#include <imtbeast/WebSocketHandshake.h>


namespace imtbeast
{


class CConnectionManager;


/**
	Messages of one WebSocket client on their way to the servlets.

	The messages are processed by a pool of threads that may wait, one at a time and in their order. So everything the processing uses
	belongs to one thread at any moment, and the release of the subscriptions is always the last step.
*/
class CWebSocketSession:
			public IWebSocketSession,
			public std::enable_shared_from_this<CWebSocketSession>
{
public:
	CWebSocketSession(CConnectionManager& connectionManager, ConnectionId connectionId, const WebSocketHandshake& handshake);

	// reimplemented (IWebSocketSession)
	virtual bool OnMessage(const QByteArray& message) override;
	virtual void OnClosed() override;

	/** Used by CMessageReservation in any thread. */
	void OnReservationReleased(qint64 size);

private:
	struct WaitingMessage
	{
		QByteArray data;
		MessageReservationPtr reservationPtr;
	};

	void StartProcessing();
	void ProcessMessages();
	void ProcessMessage(const WaitingMessage& message);
	void ProcessQuery(const imthttp::CWebSocketRequest& request, const MessageReservationPtr& reservationPtr);
	void ReleaseSubscription(const QByteArray& subscriptionId);
	void Release();

private:
	CConnectionManager& m_connectionManager;
	const ConnectionId m_connectionId;
	const WebSocketHandshake m_handshake;

	/** ID for the publishers: the ID of a subscription is chosen by the client, so it is unique only together with this one. */
	const QByteArray m_publicId;

	// Protects the members of the queue
	QMutex m_mutex;
	QList<WaitingMessage> m_messages;
	/** The memory of the messages that wait or are processed, with the queries that are not answered. */
	qint64 m_reservedSize = 0;
	bool m_isProcessing = false;
	bool m_isReadingPaused = false;
	bool m_isClosed = false;
	bool m_isReleased = false;

	// Used only by the processing. The publishers know a subscription until its request is destroyed
	std::vector<std::unique_ptr<imthttp::CWebSocketRequest>> m_subscriptions;
	QByteArrayList m_clientIds;
};


} // namespace imtbeast


