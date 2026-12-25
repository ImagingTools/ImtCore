// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <memory>

// Qt includes
#include <QtCore/QMutex>
#include <QtCore/QSharedPointer>
#include <QtCore/QStringList>
#include <QtNetwork/QHostAddress>

// ImtCore includes
#include <imthttp/CWebSocketRequest.h>
#include <imthttp/CWebSocketSender.h>


class QWebSocket;


namespace imthttp
{


class CWebSocketServerComp;


/**
	A connected client of the WebSocket server: the queue of its messages and the requests of its subscriptions.
	The socket itself lives in the thread of the server and is not touched here. The messages are processed by the threads of the server
	(see CWebSocketServerComp), one after another in the order they came, never two at once. An idle client uses no thread.
	Only the answers of the client to the requests of this server do not wait for its other messages: a thread that processes such a message
	can be the one that waits for the answer.
*/
class CWebSocketConnection: public std::enable_shared_from_this<CWebSocketConnection>
{
public:
	/**
		It should be created in the thread of the server.
	*/
	CWebSocketConnection(CWebSocketServerComp& server, QWebSocket& webSocket);
	~CWebSocketConnection();

	CWebSocketConnection(const CWebSocketConnection&) = delete;
	CWebSocketConnection& operator=(const CWebSocketConnection&) = delete;

	QByteArray GetConnectionId() const;
	const QSharedPointer<CWebSocketSender>& GetSender() const;

	/**
		Put a message into the queue.
	*/
	void AddMessage(const QString& textMessage);

	/**
		The client is gone: the waiting messages are dropped and the requests of the subscriptions are released, after the message that is
		processed now.
	*/
	void Close();

	/**
		Release the requests of the subscriptions at once. No message may be processed meanwhile: it is for the server that has stopped its
		threads.
	*/
	void ReleaseRequests();

private:
	struct MessageQueue
	{
		explicit MessageQueue(bool isAnswerQueue)
			:isAnswers(isAnswerQueue)
		{
		}

		const bool isAnswers;
		QStringList messages;
		bool isProcessing = false;
	};

	/**
		Let a thread of the server process the queue; the lock of the queues is held.
	*/
	void ScheduleLocked(MessageQueue& queue);
	void ProcessQueue(MessageQueue& queue);
	void ProcessTextMessage(const QString& textMessage, bool isAnswer);

	/**
		The answer is sent when the response is ready: at once, or later by a worker that processes the request.
	*/
	void ProcessQuery(const CWebSocketRequest& webSocketRequest, const QString& textMessage);

	/**
		The client has stopped a subscription, its request is not needed any more.
	*/
	void ReleaseRequest(const QByteArray& subscriptionId);

private:
	CWebSocketServerComp& m_server;

	const QByteArray m_connectionId;
	// The properties of the socket that the threads need, the socket belongs to the thread of the server
	const QHostAddress m_remoteAddress;
	const QString m_subprotocol;
	const QByteArray m_forwardedFor;
	const QSharedPointer<CWebSocketSender> m_senderPtr;

	mutable QMutex m_queueMutex;
	MessageQueue m_messages{false};
	MessageQueue m_answers{true};
	bool m_isClosed = false;

	// Used only by the thread that processes the messages
	QList<CWebSocketRequest*> m_subscriptionRequests;
};


typedef std::shared_ptr<CWebSocketConnection> CWebSocketConnectionPtr;


} // namespace imthttp
